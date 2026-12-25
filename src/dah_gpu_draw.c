/*
 * GPU draw path for the SDL3 back end (DAH_GPU_DRAW=1).
 *
 * The CPU rasteriser is what makes this title run at 1.5 fps: it evaluates
 * every pixel of a 3D scene in C (sample_tex, rc_texel, xf_rows were the top
 * self-profile symbols). This module takes the batches the pushbuffer executor
 * already decodes and rasterises them on the GPU instead.
 *
 * Division of labour, and why: the executor hands a back end vertices already
 * in *surface pixels* with texel-space UVs (see nv2a_backend.h). Converting
 * those to clip space and 0..1 UVs is a handful of arithmetic per vertex, so it
 * is done here on the CPU, which keeps the shaders free of uniforms and the
 * pipeline cache tiny. The part that actually costs -- coverage, filtering,
 * blending over millions of pixels -- moves to the GPU, which is the point.
 *
 * Vulkan's NDC has y pointing down, the same direction as NV2A surface pixels,
 * so the mapping is a straight scale with no flip. Depth is passed through as
 * the title produced it, per the toolkit's back-end note that window z is
 * compared as-is.
 *
 * Registering .draw is all-or-nothing: backend_draws() in the executor routes
 * every batch to the back end and stops rasterising itself, so this cannot be
 * landed half-done alongside the CPU path. Hence the opt-in: with the variable
 * off the binary behaves exactly as before, and a regression is one variable
 * away from the known-good path.
 */

#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include <glslang/Include/glslang_c_interface.h>
#if defined(DAH_HAVE_SPIRV_CROSS)
#include <spirv_cross_c.h>
#endif
#include <glslang/Public/resource_limits_c.h>

#include "nv2a_backend.h"
#include "nv2a_vsh_glsl.h"
/* d3d8_dxt_decode_texel: the same DXT1/3/5 decoder the software rasteriser uses,
 * so both back ends turn compressed texels into the same ARGB. */
#include "d3d/d3d8_swizzle.h"

#define DDG_LOG(...) fprintf(stderr, "[GPU-DRAW] " __VA_ARGS__)

/* Guest virtual address -> host pointer, same translation the back end uses. */
extern uintptr_t g_xbox_mem_offset;
#define GUEST_PTR(va) ((void *)((uintptr_t)(uint32_t)(va) + g_xbox_mem_offset))

/* Implemented in dah_gpu_sdl3.c; declared here for the callers below. */
#include "dah_xr_gpu.h"
#include "dah_gpu_gather.h"
#include "dah_gpu_warm.h"
#include "dah_paths.h"
#include "dah_vr_present.h"
#include "dah_vr_view.h"

int  dah_gpu_draw_enabled(void);
void dah_gpu_draw_dump(void);
void dah_gpu_draw_stats(void);
int  dah_gpu_draw_accepts(const Nv2aSurface *s, const Nv2aRenderState *rs,
                          const Nv2aTexture *tex);
static int ddg_tex_format(uint32_t fmt, SDL_GPUTextureFormat *out,
                          uint32_t *bpp);
void dah_gpu_draw(const Nv2aSurface *s, const Nv2aBatch *b);

/* ------------------------------------------------------------------ shaders */

/* Positions arrive pre-transformed, so the vertex shader is a pass-through. */
static const char *ddg_vert_src =
    "#version 450\n"
    "layout(location = 0) in vec4 aPos;\n"
    "layout(location = 1) in vec4 aCol;\n"
    "layout(location = 2) in vec2 aUV;\n"
    "layout(location = 3) in vec4 aSpec;\n"
    "layout(location = 4) in vec4 aFog;\n"
    "layout(location = 5) in vec4 aT0;\n"
    "layout(location = 6) in vec4 aT1;\n"
    "layout(location = 7) in vec4 aT2;\n"
    "layout(location = 8) in vec4 aT3;\n"
    "layout(location = 0) out vec4 vCol;\n"
    "layout(location = 1) out vec2 vUV;\n"
    "layout(location = 2) out vec4 vSpec;\n"
    "layout(location = 3) out vec4 vFog;\n"
    "layout(location = 4) out vec4 vT0;\n"
    "layout(location = 5) out vec4 vT1;\n"
    "layout(location = 6) out vec4 vT2;\n"
    "layout(location = 7) out vec4 vT3;\n"
    "void main(void) { vCol = aCol; vUV = aUV; vSpec = aSpec; vFog = aFog;"
    " vT0 = aT0; vT1 = aT1; vT2 = aT2; vT3 = aT3;"
    " gl_Position = aPos; }\n";

static const char *ddg_frag_plain_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void) { oCol = vCol; }\n";

/* SDL's Vulkan backend builds a graphics pipeline layout out of four
 * descriptor sets: 0 = vertex samplers, 1 = vertex uniform buffers,
 * 2 = fragment samplers, 3 = fragment uniform buffers. A fragment sampler
 * therefore lives in SET 2, not set 0 -- and `layout(binding = 0)` alone
 * defaults to set 0, which is the vertex set. SDL then writes the descriptor
 * where it expects it and the shader reads an unbound one, which on NVIDIA
 * reads back as clean black rather than faulting. Hence set = 2 on every
 * fragment-stage sampler. */
static const char *ddg_frag_tex_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(set = 2, binding = 0) uniform sampler2D t0;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void) { oCol = vCol * texture(t0, vUV); }\n";

/* Diagnostic: the texel with nothing multiplied in, so a black screen says the
 * sample is black and a lit one says the vertex colour or the blend is. */
static const char *ddg_frag_texonly_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(set = 2, binding = 0) uniform sampler2D t0;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void) { oCol = texture(t0, vUV); }\n";

/* Diagnostic: a flat colour that ignores both inputs. If geometry that is
 * invisible in the real shader shows up here, the triangles are rasterising and
 * only their COLOUR is missing -- which points at the NV2A lighting and
 * register-combiner stage we do not implement, not at rasterisation. */
static const char *ddg_frag_col_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void) { oCol = vec4(1.0, 0.0, 1.0, 1.0); }\n";

/* Multi-stage passes.
 *
 * NV2A lets a pass read up to four textures and combine them, and this title
 * does it on 95% of its batches: measured here, 81133 of 85500 batches carry
 * texture1, texture2 and texture3. Sampling stage 0 alone shows whatever the
 * first stage holds -- detail, noise and mask maps -- which is why the saucer
 * and the Earth appeared but painted over with coloured stripes. Modulating the
 * stages together is the NV2A default and what the combiner reduces to for the
 * common program. */
/* Combining stages -- neither candidate tried here is right.
 *
 * Both were retested after the blend-state fix, which is what had been making
 * the multi-stage path draw solid black; that part turned out not to be a
 * mystery, just the same forced-alpha bug. With blending correct:
 *
 *   product (the D3D MODULATE default) -- the screen goes black. The extra
 *                                        stages are mostly zero, so a product
 *                                        annihilates the colour stage 0 had.
 *   maximum                            -- the screen lights up, but with dense
 *                                        static, because max lifts noise out of
 *                                        stages that were meant to gate the
 *                                        colour, not merge with it.
 *   stage 0 alone                      -- the recognisable scene, and still the
 *                                        default.
 *
 * So the extra stages are combiner inputs whose meaning NV2A takes from the
 * register combiner program, which this back end cannot see -- see
 * docs/gpu-device-loss-plan.md. Guessing at the arithmetic does not get closer.
 * max() is kept because it at least renders, which makes it the useful one to
 * have on hand while the combiner work is done. */
static const char *ddg_frag_tex2_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(set = 2, binding = 0) uniform sampler2D t0;\n"
    "layout(set = 2, binding = 1) uniform sampler2D t1;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void)\n"
    "{\n"
    "    vec4 a = vCol * texture(t0, vUV);\n"
    "    vec4 b = texture(t1, vUV);\n"
    "    oCol = vec4(max(a.rgb, b.rgb), max(a.a, b.a));\n"
    "}\n";

static const char *ddg_frag_tex3_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(set = 2, binding = 0) uniform sampler2D t0;\n"
    "layout(set = 2, binding = 1) uniform sampler2D t1;\n"
    "layout(set = 2, binding = 2) uniform sampler2D t2;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void)\n"
    "{\n"
    "    vec4 a = vCol * texture(t0, vUV);\n"
    "    vec4 b = texture(t1, vUV);\n"
    "    vec4 c = texture(t2, vUV);\n"
    "    oCol = vec4(max(max(a.rgb, b.rgb), c.rgb), max(max(a.a, b.a), c.a));\n"
    "}\n";

static const char *ddg_frag_tex4_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(set = 2, binding = 0) uniform sampler2D t0;\n"
    "layout(set = 2, binding = 1) uniform sampler2D t1;\n"
    "layout(set = 2, binding = 2) uniform sampler2D t2;\n"
    "layout(set = 2, binding = 3) uniform sampler2D t3;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void)\n"
    "{\n"
    "    vec4 a = vCol * texture(t0, vUV);\n"
    "    vec4 b = texture(t1, vUV);\n"
    "    vec4 c = texture(t2, vUV);\n"
    "    vec4 d = texture(t3, vUV);\n"
    "    oCol = vec4(max(max(max(a.rgb, b.rgb), c.rgb), d.rgb),\n"
    "                max(max(max(a.a, b.a), c.a), d.a));\n"
    "}\n";

/* Diagnostic: the interpolated UV as colour, so a black triangle means the UVs
 * are degenerate rather than the texels being black.
 *
 * It must NOT mention the sampler: a stage that declares one it never reads is
 * what makes SDL_CreateGPUShader fail, and a failed shader here silently drops
 * the whole GPU path back to the CPU rasteriser -- which then draws a perfectly
 * good picture and makes the diagnostic look like a result. Compiled with
 * num_samplers 0 and bound with no sampler for the same reason. */
static const char *ddg_frag_uv_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void) { oCol = vec4(fract(vUV * 4.0), 0.0, 1.0); }\n";

/* Diagnostic: a constant, with no sampler at all, so a red window proves the
 * textured batches really are drawn and a black one proves they are not. */
static const char *ddg_frag_flat_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void) { oCol = vec4(1.0, 0.0, 0.0, 1.0); }\n";

/* ------------------------------------------------------------------- state */

/* pos(4) + diffuse(4) + uv(2) + specular(4) + fog(4). The last two are the
 * combiner's v1 and fog registers; see nv2a_backend.h on why a back end needs
 * them at all. */
#define DDG_VB_STRIDE (34 * sizeof(float))

typedef struct {
    float x, y, z, w;
    float r, g, b, a;
    float u, v;
    /* Must stay in lockstep with DDG_VB_STRIDE: the writer walks this with d++
     * while the GPU walks it with the stride, so any difference between the two
     * silently interleaves the vertices instead of faulting. */
    float sr, sg, sb, sa;
    float fr, fg, fb, fa;
    /* Per-stage texture coordinates (s, t, r, q), normalised: Nv2aVertex.tc. */
    float t[4][4];
} DdgVertex;

_Static_assert(sizeof(DdgVertex) == DDG_VB_STRIDE,
               "DdgVertex and DDG_VB_STRIDE must describe the same vertex");

static SDL_GPUDevice *ddg_dev;
/* The depth/stencil format, chosen once in dah_gpu_draw_init: D24S8 matches the
 * NV2A's 24-bit depth, but Apple GPUs have no D24_UNORM_S8_UINT at all, so a
 * device without it gets D32_FLOAT_S8_UINT. DAH_GPU_DEPTH32=1 forces that, so
 * the wider format's depth compares and polygon offset can be checked on Linux
 * before there is a Mac (docs/macos-build-plan.md, phase 4). */
static SDL_GPUTextureFormat ddg_depth_fmt = SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
static int            ddg_active;          /* the draw path is registered */
static int            ddg_failed;

static SDL_GPUShader *ddg_vs, *ddg_fs_plain, *ddg_fs_tex, *ddg_fs_texonly, *ddg_fs_col;
static SDL_GPUShader *ddg_fs_tex2, *ddg_fs_tex3, *ddg_fs_tex4;
static SDL_GPUShader *ddg_fs_uv, *ddg_fs_flat;
static SDL_GPUSampler *ddg_samp_near, *ddg_samp_lin;
/* Sampler table: [linear][u wrap][v wrap].
 *
 * Both samplers in use were created CLAMP_TO_EDGE and the title's own wrap modes were
 * never read, so a texture sampled with coordinates outside [0,1] got the edge texel
 * instead of the wrapped one -- and the Earth geometry does exactly that, with UVs
 * like (-92.754, 508.142) against a 256x256 map. */
static SDL_GPUSampler *ddg_samps[2][3][3];
static const Nv2aTexture *ddg_stage_tex[4];

/* NV2A address modes: 1 WRAP, 2 MIRROR, 3 CLAMP, 4 BORDER, 5 CLAMP_TO_EDGE,
 * 6 MIRROR_ONCE. Unknown falls back to wrap, the D3D default and what the
 * out-of-range UVs seen here clearly expect. */
static int ddg_wrap_index(uint32_t a)
{
    switch (a) {
    case 1:  return 0;            /* WRAP */
    case 2:  return 2;            /* MIRROR */
    case 6:  return 2;            /* MIRROR_ONCE: closest SDL offers */
    case 3:
    case 5:  return 1;            /* CLAMP, CLAMP_TO_EDGE */
    case 4:  return 1;            /* BORDER: no border colour plumbed */
    default: return 0;
    }
}

/* Texture filtering (docs/graphics-improvement-plan.md, phases 0 and 1).
 *
 * DAH_GPU_MIPS (default on): textures carry the title's own mip chain, and the
 * sampler follows the title's SET_TEXTURE_FILTER word -- min and mag filter,
 * mip mode, LOD bias -- as xemu does (pgraph/vk/texture.c). Off, every texture
 * has one level and every sampler filters linearly: the path before 12-06.
 *
 * DAH_GPU_ANISO = 2..16: anisotropic filtering on every sampler that filters
 * linearly. An enhancement, not console behaviour: off by default, on in
 * tools/play.sh. */
static int ddg_mips = 1;
static int ddg_aniso;
/* DAH_GPU_TRILINEAR=1: trilinear filtering everywhere, with mip chains
 * GENERATED on the GPU from level 0 for textures the title gave none -- which
 * is nearly all of DAH's (measured 12-06: 527 of 529 textures have one level,
 * though the title asks for trilinear on many). An enhancement: on the console
 * those shimmer at a distance. */
static int ddg_trilinear;
/* Against shimmer in the distance, which a headset shows far more than a screen: the head never
 * holds still. Both are on in the Android build and off elsewhere.
 * DAH_GPU_A2C=1: with MSAA, an alpha-tested draw that does not blend (leaves, fences, gravel)
 * turns its alpha into sample coverage, as the browser renderer does (dah_rc_glsl.h).
 * DAH_GPU_MIP_BIAS: levels added to the title's own bias; above 0 is softer and calmer. */
#ifdef __ANDROID__
static int ddg_a2c = 1;
static float ddg_mip_bias = 0.5f;
#else
static int ddg_a2c;
static float ddg_mip_bias;
#endif
/* What the title asks for, for the periodic line: [min filter][mag filter]. */
static unsigned long ddg_filter_seen[8][8];
/* Textures created, and how many of those the title gave mip levels
 * (format word MIPMAP_LEVELS > 1, swizzled) and how many got them on the GPU. */
static unsigned long ddg_n_tex_made, ddg_n_tex_guest_mips, ddg_n_tex_gpu_mips;
static unsigned long ddg_levels_seen[16];

#define DDG_SAMP_CACHE 256
static struct { uint32_t key; SDL_GPUSampler *s; } ddg_samp_cache[DDG_SAMP_CACHE];
static int ddg_samp_cache_n;

/* The F1 menu (src/dah_settings.c) changes anisotropy and trilinear from the
 * window thread; the draw thread picks the change up here, before its next
 * sampler, and empties the cache so every sampler is made again. SDL defers
 * a released sampler's destruction until submitted work no longer uses it.
 * Textures already made keep the mip levels they have: trilinear newly on
 * reaches a texture with no chain at its next load. */
static int ddg_filter_gen, ddg_filter_gen_seen, ddg_aniso_req, ddg_tri_req;

void dah_gpu_draw_set_filtering(int aniso, int trilinear)
{
    __atomic_store_n(&ddg_aniso_req, aniso > 16 ? 16 : aniso, __ATOMIC_RELAXED);
    __atomic_store_n(&ddg_tri_req, trilinear != 0, __ATOMIC_RELAXED);
    __atomic_add_fetch(&ddg_filter_gen, 1, __ATOMIC_RELEASE);
}

static void ddg_filter_pick_up(void)
{
    int g = __atomic_load_n(&ddg_filter_gen, __ATOMIC_ACQUIRE), i;
    if (g == ddg_filter_gen_seen)
        return;
    ddg_filter_gen_seen = g;
    ddg_aniso = __atomic_load_n(&ddg_aniso_req, __ATOMIC_RELAXED);
    ddg_trilinear = __atomic_load_n(&ddg_tri_req, __ATOMIC_RELAXED);
    for (i = 0; i < ddg_samp_cache_n; i++)
        SDL_ReleaseGPUSampler(ddg_dev, ddg_samp_cache[i].s);
    ddg_samp_cache_n = 0;
    DDG_LOG("filtering now: anisotropic %d, trilinear %d (F1 menu)\n", ddg_aniso, ddg_trilinear);
}

static SDL_GPUSampler *ddg_sampler_for(const Nv2aTexture *t, int linear)
{
    int u = t ? ddg_wrap_index(t->addr_u) : 0;
    int v = t ? ddg_wrap_index(t->addr_v) : 0;
    SDL_GPUSampler *s;

    ddg_filter_pick_up();

    if (t && (ddg_mips || ddg_aniso > 1)) {
        static const SDL_GPUSamplerAddressMode modes[3] = {
            SDL_GPU_SAMPLERADDRESSMODE_REPEAT,
            SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
            SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT,
        };
        uint32_t minf = (t->filter >> 16) & 0x3F, magf = (t->filter >> 24) & 0xF;
        uint32_t bias = ddg_mips ? (t->filter & 0x1FFF) : 0;
        /* NV2A: BOX is point sampling, TENT and the convolution are linear.
         * A filter of 0 (never set) keeps the old linear default. Mip mode:
         * the *_LOD0 filters (1, 2, 7) sample level 0 only, *_NEARESTLOD
         * (3, 4) pick the nearest level, *_TENT_LOD (5, 6) blend two. */
        int min_lin = !ddg_mips || minf == 0 || minf == 2 || minf == 4 || minf == 6 || minf == 7;
        int mag_lin = !ddg_mips || magf != 1;
        int mip = !ddg_mips ? 0 : (minf == 3 || minf == 4) ? 1 : (minf == 5 || minf == 6) ? 2 : 0;
        if (ddg_mips && ddg_trilinear)
            mip = 2;
        int aniso = ddg_aniso > 1 && min_lin ? ddg_aniso : 0;
        uint32_t key = (uint32_t)min_lin | (uint32_t)mag_lin << 1 | (uint32_t)mip << 2
                     | (uint32_t)u << 4 | (uint32_t)v << 6 | bias << 8 | (aniso ? 1u << 21 : 0);
        int i;

        if (ddg_mips)
            ddg_filter_seen[minf & 7][magf & 7]++;
        for (i = 0; i < ddg_samp_cache_n; i++)
            if (ddg_samp_cache[i].key == key)
                return ddg_samp_cache[i].s;
        if (ddg_samp_cache_n < DDG_SAMP_CACHE) {
            SDL_GPUSamplerCreateInfo si;
            float b;
            memset(&si, 0, sizeof si);
            si.min_filter = min_lin ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
            si.mag_filter = mag_lin ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
            si.mipmap_mode = mip == 2 ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR
                                      : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
            si.address_mode_u = modes[u];
            si.address_mode_v = modes[v];
            si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            /* 13-bit signed, 1/256ths (xemu pgraph_convert_lod_bias_to_float),
             * clamped to the 2.0 every Vulkan device must accept. */
            b = (float)((bias & 0x1000) ? (int)(bias | ~0x1FFFu) : (int)bias) / 256.0f;
            if (mip)
                b += ddg_mip_bias;
            si.mip_lod_bias = b > 2.0f ? 2.0f : b < -2.0f ? -2.0f : b;
            si.min_lod = 0.0f;
            si.max_lod = mip ? 1000.0f : 0.0f;    /* the texture's level count clamps it */
            si.enable_anisotropy = aniso > 0;
            si.max_anisotropy = (float)aniso;
            s = SDL_CreateGPUSampler(ddg_dev, &si);
            if (s) {
                ddg_samp_cache[ddg_samp_cache_n].key = key;
                ddg_samp_cache[ddg_samp_cache_n].s = s;
                ddg_samp_cache_n++;
                return s;
            }
        }
        /* cache full or creation failed: the old samplers below */
    }
    s = ddg_samps[linear ? 1 : 0][u][v];
    return s ? s : (linear ? ddg_samp_lin : ddg_samp_near);
}

/* Pipeline cache, keyed by: textured | blend<<1 | depth<<2 | texonly<<3 | uv<<4. */
#define DDG_PIPE_MAX 8192
static SDL_GPUGraphicsPipeline *ddg_pipes[DDG_PIPE_MAX];
static uint64_t ddg_pipe_keys[DDG_PIPE_MAX];   /* full key per slot; 0 = empty */

/* The frame's render target and depth buffer, sized to the surface. */
static SDL_GPUTexture *ddg_rt, *ddg_depth;
static SDL_GPUFence *ddg_fence;   /* last frame's submit, waited by the window thread */
/* Surface cache size. Eviction is least recently used (ddg_targets), so this is a
 * working-set size, not a hard ceiling on how many surfaces a title may use. */
#define DDG_RT_MAX 64
#define DDG_RT_USED (dah_vr_stereo() ? DDG_RT_MAX : 32)     /* two eyes: twice the targets */
static struct { uint32_t va, w, h; int open; unsigned long draws, last_use;
                SDL_GPUTexture *rt, *depth, *ms; }
    ddg_rts[DDG_RT_MAX];
/* MSAA (docs/graphics-improvement-plan.md, phase 3): DAH_GPU_MSAA = 2, 4 or 8.
 * The target the rest of this file knows (ddg_rt: sampled, presented,
 * downloaded) stays single-sampled. Draws go into a multisampled twin,
 * ddg_ms, resolved into ddg_rt at the end of every pass, so ddg_rt is always
 * current when something reads it. The depth target is multisampled too. */
static SDL_GPUTexture *ddg_ms;
static SDL_GPUSampleCount ddg_samples = SDL_GPU_SAMPLECOUNT_1;

/* The colour attachment for a pass into the current target. */
static SDL_GPUColorTargetInfo ddg_color_target(SDL_GPULoadOp ld, SDL_FColor cc)
{
    SDL_GPUColorTargetInfo t;
    memset(&t, 0, sizeof t);
    t.clear_color = cc;
    t.load_op = ld;
    if (ddg_ms) {
        t.texture = ddg_ms;
        t.store_op = SDL_GPU_STOREOP_RESOLVE_AND_STORE;
        t.resolve_texture = ddg_rt;
    } else {
        t.texture = ddg_rt;
        t.store_op = SDL_GPU_STOREOP_STORE;
    }
    return t;
}
static unsigned long ddg_rt_tick;      /* bumped per ddg_targets call: LRU clock */
static unsigned long ddg_n_rt_evict;
/* Draws refused because their texture format has no conversion, per NV2A format
 * code, so the formats worth adding first are measured rather than guessed
 * (docs/gpu-audit.md finding 3). Printed every 600 flips while nonzero. */
static unsigned long ddg_fmt_reject[256];   /* slots recycled (LRU) */
static int ddg_rt_n;
static uint32_t ddg_rt_va;
/* Two eyes (src/dah_vr_view.c): every surface the game draws into has a second target for the
 * right eye, found by its address with the low bit set (surfaces are aligned). 0 or 1. */
static uint32_t ddg_eye;
/* The target a batch draws into has to carry its own "already cleared this
 * frame" flag. With one global flag, every switch between the two back buffers
 * re-ran the clear and wiped what the other pass had drawn. */
static int ddg_open_dummy;
static int *ddg_open_cur = &ddg_open_dummy;
static uint32_t ddg_rt_w, ddg_rt_h;
/* Internal resolution (docs/graphics-improvement-plan.md, phase 2):
 * DAH_GPU_RES_SCALE = 1..4. Render targets are this many times the guest's
 * size in each direction. Everything the guest or a tool can observe stays at
 * the guest's size: ddg_rt_w/h, ddg_rts[].w/h and the cache keys are guest
 * pixels, and dah_gpu_draw_download box-filters back down. Positions and
 * texture coordinates reach the GPU normalised to the guest's sizes, so they
 * scale by themselves; only pixel rectangles (viewport, scissor) and texture
 * sizes are multiplied, at the point they are handed to SDL. */
static uint32_t ddg_scale = 1;
static uint32_t ddg_clear_rgba;           /* last clear colour the title asked for */
static int      ddg_frame_open;           /* a batch has been drawn this frame */
static int      ddg_frame_ready;          /* a completed frame is ready to show */

/* Upload ring.
 *
 * Every batch is its own submit, and SDL gives no ordering between two submits
 * on the same queue unless a fence says so. Reusing one vertex buffer and one
 * staging buffer for every batch therefore lets a batch memcpy over bytes the
 * previous submit is still reading on the GPU -- undefined in Vulkan, and here
 * it showed up as a texture whose GPU copy held a DIFFERENT texture's pixels
 * (read back and compared against the source bytes, which were correct).
 *
 * So each batch takes a slot, and a slot may only be reused once the fence from
 * the submit that last used it has signalled. RING deep enough that the wait is
 * almost always a non-blocking SDL_QueryGPUFence hit. */
#define DDG_RING 8
static struct {
    SDL_GPUBuffer         *vb;
    SDL_GPUTransferBuffer *vtb;      /* vertex staging  */
    SDL_GPUTransferBuffer *ttb;      /* texture staging */
    uint32_t vb_bytes, vtb_bytes, ttb_bytes, ttb_used;
    SDL_GPUFence *fence;             /* the submit that last used this slot */
} ddg_ring[DDG_RING];
static int ddg_ring_i;

/* DAH_GPU_GATHER=1 (the default with any VR switch): batches go to dah_gpu_gather.c instead of one submit each. 2 is a test: with
 * two eyes the left is drawn the old way and the right gathered, so that DAH_STEREO=0
 * DAH_VR_CHECK=1 compares the two ways in one picture. */
static int ddg_gather;
#define DDG_GATHERS (ddg_gather == 1 || (ddg_gather == 2 && ddg_eye))
static const void *ddg_push;                    /* this batch's vertex uniforms, for gather_draw */
static uint32_t ddg_push_size, ddg_put_v, ddg_put_i;
static unsigned long ddg_batch_id;              /* one for both eyes */

static void ddg_gather_flush(void);

/* Vertex programs on the GPU (dah_gpu_draw_program). While a program batch is
 * being drawn, ddg_prog points at it and ddg_prog_vs is its vertex shader;
 * every other batch sees both NULL and takes the pass-through shader. */
static const Nv2aProgramBatch *ddg_prog;
/* Present pass, defined with dah_gpu_draw_publish; compiled at init. */
static const char *ddg_p_vs_src, *ddg_p_fs_src;
static SDL_GPUShader *ddg_p_vs, *ddg_p_fs;
static SDL_GPUShader *ddg_prog_vs;
static int ddg_prog_refused;
static struct {
    SDL_GPUBuffer *ib;
    SDL_GPUTransferBuffer *itb;
    uint32_t bytes;
} ddg_pring[DDG_RING];

/* Blocks until the slot's previous submit is finished and drops its fence. */
/* Textures evicted from the cache, kept alive until the submit that could still
 * be reading them has finished.
 *
 * Releasing a texture the moment its slot is reused is wrong in two ways at
 * once. The obvious one is a submit still in flight. The sharper one is a
 * command buffer recorded earlier in this same frame and not yet submitted:
 * with four texture stages per batch the cache churns on nearly every batch, so
 * a later stage's creation can evict the very texture an earlier stage of this
 * or a previous batch is about to bind. The bind then names a destroyed VkImage.
 * Vulkan does not raise; the descriptor write comes out invalid and every
 * sampler in that set reads black -- which is exactly how the multi-stage path
 * looked, and why duplicating stage 0 into every slot made it draw again.
 *
 * Parked per ring slot and destroyed in ddg_ring_slot, after that slot's fence
 * has signalled, so nothing can still be reading them. */
#define DDG_ZOMBIE_MAX 512
static SDL_GPUTexture *ddg_zombie[DDG_RING][DDG_ZOMBIE_MAX];
static int ddg_zombie_n[DDG_RING];

/* The same argument for the staging buffers. ddg_tex_upload grows the ring
 * slot's transfer buffer when a texture will not fit, and used to release the
 * old one right there -- but copy passes recorded earlier in this same command
 * buffer still name it, and a command buffer is not submitted until the batch
 * ends. Releasing it hands back memory the pending copies are going to read.
 * Parked and destroyed on the fence instead, exactly like the textures. */
static SDL_GPUTransferBuffer *ddg_zombie_tb[DDG_RING][DDG_ZOMBIE_MAX];
static int ddg_zombie_tb_n[DDG_RING];

static void ddg_retire_transfer_buffer(SDL_GPUTransferBuffer *tb)
{
    int n = ddg_zombie_tb_n[ddg_ring_i];

    if (!tb || gather_retire_transfer_buffer(tb))
        return;
    if (n < DDG_ZOMBIE_MAX) {
        ddg_zombie_tb[ddg_ring_i][n] = tb;
        ddg_zombie_tb_n[ddg_ring_i] = n + 1;
        return;
    }
    SDL_ReleaseGPUTransferBuffer(ddg_dev, tb);
}

static void ddg_retire_texture(SDL_GPUTexture *tex)
{
    int n = ddg_zombie_n[ddg_ring_i];

    if (!tex || gather_retire_texture(tex))
        return;
    if (n < DDG_ZOMBIE_MAX) {
        ddg_zombie[ddg_ring_i][n] = tex;
        ddg_zombie_n[ddg_ring_i] = n + 1;
        return;
    }
    /* Only reachable if one ring slot accumulates more retirements than a whole
     * frame can churn; releasing is the lesser evil compared to leaking. */
    SDL_ReleaseGPUTexture(ddg_dev, tex);
}

static int ddg_ring_slot(void)
{
    SDL_GPUFence *f;

    ddg_ring_i = (ddg_ring_i + 1) % DDG_RING;
    f = ddg_ring[ddg_ring_i].fence;
    if (f) {
        if (!SDL_QueryGPUFence(ddg_dev, f) &&
            !SDL_WaitForGPUFences(ddg_dev, true, &f, 1)) {
            DDG_LOG("ring fence wait failed: %s\n", SDL_GetError());
            SDL_ReleaseGPUFence(ddg_dev, f);
            ddg_ring[ddg_ring_i].fence = NULL;
            return 0;
        }
        SDL_ReleaseGPUFence(ddg_dev, f);
        ddg_ring[ddg_ring_i].fence = NULL;
    }
    /* This slot's submit has finished, so anything retired the last time round
     * is now safe to destroy. */
    for (int i = 0; i < ddg_zombie_n[ddg_ring_i]; i++)
        SDL_ReleaseGPUTexture(ddg_dev, ddg_zombie[ddg_ring_i][i]);
    ddg_zombie_n[ddg_ring_i] = 0;
    for (int i = 0; i < ddg_zombie_tb_n[ddg_ring_i]; i++)
        SDL_ReleaseGPUTransferBuffer(ddg_dev, ddg_zombie_tb[ddg_ring_i][i]);
    ddg_zombie_tb_n[ddg_ring_i] = 0;
    return 1;
}

/* Vertex upload. */
static SDL_GPUBuffer        *ddg_vb;
static uint32_t              ddg_vb_bytes;

/* ── Last-draw snapshot, for the fatal fault reporter ──────────────────
 * When libnvidia-eglcore faults during a draw the backtrace gives a bare RIP in a
 * library with no symbols, reached through SDL: nothing in it says WHICH batch was
 * in flight. The parameters that choose the pipeline and the vertex fetch are the
 * whole diagnosis, so record them per draw and let the fault handler print them.
 * Declared weak in main.c so this file stays optional to the build.
 */
static unsigned long ddg_draw_seq;
static uint32_t ddg_draw_count, ddg_draw_ntex, ddg_draw_blend, ddg_draw_depth;
static uint32_t ddg_draw_tex, ddg_draw_w, ddg_draw_h, ddg_draw_vb;
static int ddg_draw_slot;
/* What was ACTUALLY bound, not what the batch asked for. A NULL here while the
 * pipeline declares a sampler is a NULL image view handed to the driver, which
 * is the shape of a fault at a small offset from zero inside libnvidia-eglcore.
 */
static void *ddg_draw_t0, *ddg_draw_s0;

void dah_gpu_draw_describe(void);
void dah_gpu_draw_describe(void)
{
    if (!ddg_draw_seq) { fprintf(stderr, "  [GPU] no draw submitted yet\n"); return; }
    /* The vertex buffer that matters is the ring slot's, not the vestigial ddg_vb
     * (declared, never assigned -- reading it here produced a bogus OVERRUN). */
    fprintf(stderr, "  [GPU] draw #%lu verts=%u ntex=%u blend=%u depth=%u "
            "tex=0x%08X rt=%ux%u slot=%d vb=%p vb_bytes=%u need=%u%s\n",
            ddg_draw_seq, ddg_draw_count, ddg_draw_ntex, ddg_draw_blend,
            ddg_draw_depth, ddg_draw_tex, ddg_draw_w, ddg_draw_h,
            ddg_draw_slot, (void *)ddg_ring[ddg_draw_slot].vb, ddg_draw_vb,
            ddg_draw_count * (uint32_t)DDG_VB_STRIDE,
            ddg_draw_count * (uint32_t)DDG_VB_STRIDE > ddg_draw_vb ? "  <-- OVERRUN" : "");
    fprintf(stderr, "  [GPU]   bound: texture=%p sampler=%p%s\n",
            ddg_draw_t0, ddg_draw_s0,
            (ddg_draw_ntex && (!ddg_draw_t0 || !ddg_draw_s0))
                ? "  <-- NULL BIND with a textured pipeline" : "");
    fflush(stderr);
}
static SDL_GPUTransferBuffer *ddg_vtb;
static uint32_t              ddg_vtb_bytes;
static DdgVertex            *ddg_stage;
static uint32_t              ddg_stage_n;

/* Texture cache: guest texture -> GPU texture.
 *
 * The key is the whole tuple, not a hash of it: offset alone collides across
 * formats, and offset ^ colour -- the old key -- aliases two distinct textures
 * onto one another, which is how 3500 draws ended up uploading 2 textures.
 *
 * The hash and frame fields exist because titles rewrite texture memory in
 * place: the intro movies decode into a surface frame by frame and DAH
 * streams packages into buffers it has already handed out. A cache that never
 * looks again shows whatever was there first -- and a surface read before the
 * game filled it is solid black, which is what blacked out the whole window. */
#define DDG_TEX_SLOTS 128
typedef struct {
    uint32_t offset, color, width, height, pitch;
    SDL_GPUTextureFormat fmt;
    uint32_t bpp, stride, pprow;
    uint8_t opaque;         /* X8R8G8B8 & co: the alpha byte is not real alpha */
    /* Guest bytes are in NV2A's swizzled (Morton) layout and are unswizzled on
     * every upload. Set only for uncompressed swizzled formats read straight
     * from guest memory; a CPU-decoded source (DXT, test pattern) is linear. */
    uint8_t swz;
    /* Decoded on the CPU by nv2a_backend_decode_texture; `ghash` is over the
     * raw guest bytes, so the decode reruns only when they change. */
    uint8_t decode;
    uint64_t ghash;
    size_t bytes;
    uint64_t hash;          /* of the bytes currently on the GPU */
    uint64_t frame;         /* last frame the source was checked */
    SDL_GPUTexture *tex;
    uint8_t *saved;       /* diagnostic copy of what was last uploaded */
    /* Mip levels on the GPU (1 = level 0 only) and the texture as the title
     * described it, from which levels 1.. are re-read on every upload. */
    uint32_t levels;
    Nv2aTexture src;
    uint8_t gen_mips;     /* levels 1.. are generated from level 0, not read */
    unsigned long gathered;     /* gather_number() of the last draw that samples it */
} DdgTex;
static DdgTex *ddg_tex_hit;     /* the slot ddg_texture answered from; NULL: a render target */
static DdgTex ddg_tex[DDG_TEX_SLOTS];
static int    ddg_tex_next;
static uint64_t ddg_frame_no;
static uint32_t ddg_tex_unsupported;      /* logged once per format code */
static uint64_t ddg_n_tex_reup;

/* Counters, for the periodic line. */
static uint64_t ddg_n_draws, ddg_n_verts, ddg_n_tex, ddg_n_tex_skip, ddg_n_reject;
/* Texture skips by NV097 colour format, so a run says WHICH format came out
 * untextured (black smoke, say), not only how many. */
static uint64_t ddg_skip_fmt[256];
#define DDG_TEX_SKIP(t) (ddg_n_tex_skip++, ddg_skip_fmt[(t)->color & 0xFF]++)

/* Phase-1 bisect switches (docs/gpu-device-loss-plan.md). Each one removes one
 * part of the pass but keeps the submit, so a run says which part takes the
 * device out. Default off = the real path. These stay as diagnostics. */
static int ddg_skip_depth, ddg_skip_tex, ddg_skip_draw, ddg_skip_vb, ddg_skip_blit;
/* Sub-bisect inside the texture path, which is where the device loss lives. */
static int ddg_tex_noupload, ddg_tex_norel, ddg_tex_nocache;
/* Second bisect: the device is alive but the picture is black, so these
 * separate the three things that can make a submitted pass show nothing. */
static int ddg_no_blend, ddg_no_depth;
static int ddg_tex_only;
static int ddg_tex_flat;
static int ddg_col_flat;
static int ddg_tex_log;
static int ddg_batch_log;
/* DAH_GPU_BATCH_AT=<seconds>: log every batch of the first whole frame that
 * starts after that time (0 waiting, 1 logging, 2 done). The count-based
 * DAH_GPU_BATCH_LOG cannot aim at "the frame with the jetpack smoke in it". */
static double ddg_batch_at;
static int ddg_batch_at_state;
static double ddg_t0;
/* Sampling was conflated into one number: DAH_GPU_BATCH_LOG was both the
 * interval and the budget, so 40000 meant "log one batch in 40000, at most
 * 40000 times" and yielded two lines from a hundred thousand batches. Now the
 * interval is DAH_GPU_BATCH_EVERY (default 1) and the budget is the count. */
static int ddg_batch_every = 1;
static int ddg_bind_log;
static int ddg_pipe_log = 24;
static int ddg_max_tex = 4;
/* Multi-stage sampling is compiled and reachable via DAH_GPU_MAX_TEX, but it is
 * not the default, and it should stay that way until the combiner is modelled.
 * Measured here: 98801 of 103207 title-screen batches carry four stages, and
 * those batches are the scene -- dropping them (DAH_GPU_SKIP_MULTI) leaves only
 * the HUD. Sampling stage 0 alone is what actually paints the saucer, the Earth
 * and the console; adding the other stages, with either a product or a max,
 * made the screen go black, and a probe that ignores the samples and writes
 * flat magenta proved the multi-sampler pipeline itself rasterises fine. So the
 * extra stages are combiner inputs whose meaning NV2A takes from the register
 * combiner program, which this back end does not read yet. Stage 0 is the best
 * available approximation, not a correct one. */
static int ddg_skip_multi;
static uint32_t ddg_only_tex;
/* DAH_GPU_HIDE_TEX=<va>: drop batches whose stage-0 texture is at va -- "is
 * this the batch that draws that?" answered by its absence. */
static uint32_t ddg_hide_tex;
/* DAH_GPU_FOG_DBG=1 forces the fog factor to 1 (no fog), 2 inverts it. */
static int ddg_fog_dbg;
static int ddg_feedback = 1;
static int ddg_depth_map = 1;
static float ddg_depth_clear = 1.0f;
/* 1 = clear depth at the start of EVERY render pass. Every batch is its own
 * pass, so that wiped depth between batches and only depth-tested a batch
 * against itself: a band inside the title-screen saucer drew over the hull,
 * the logo's side faces over its front (docs/gpu-audit.md finding 11). The
 * once-per-frame clear its comments describe already happens without it --
 * `open` resets at every flip, so the frame's first pass clears and the rest
 * load. Off by default; DAH_GPU_DEPTH_CLEAR_EACH=1 restores it. */
static int ddg_depth_clear_each = 0;
static int ddg_probe_on;
static float ddg_probe_x, ddg_probe_y;
static int ddg_probe_hits;
static uint32_t ddg_dump_target;
static int ddg_skip_additive;
static int ddg_feedback_dump;
static int ddg_surface_nocache;
static uint32_t ddg_feedback_only;
static uint32_t ddg_feedback_not;
static uint32_t ddg_depth_func = 0x203;   /* NV2A arrives with GL enums */
static int ddg_stat;
static int ddg_is_target_surface(uint32_t va);

static int ddg_is_target_surface(uint32_t va)
{
    int i;
    for (i = 0; i < ddg_rt_n; i++)
        if (ddg_rts[i].va == va)
            return 1;
    return 0;
}

/* Defined further down; the feedback path needs it to dump a target at bind time. */
static void ddg_download_ppm(SDL_GPUTexture *tex, uint32_t w, uint32_t h,
                             uint32_t bpp, const char *label);
static int ddg_rt_persist;
static uint32_t ddg_drop_tex;
static uint32_t ddg_batch_of;
static uint32_t ddg_batch_target;
static unsigned long ddg_dump_tgt_n;
static int ddg_cur_idx = -1;
static int ddg_vert_log;
static float ddg_batch_rhw;
static int ddg_vert_log_n;
/* True the first time a colour surface VA is seen, so every surface the title
 * rasterises into gets at least one geometry log line and none can be missed by
 * sampling. */
static int ddg_new_surface(uint32_t va)
{
    static uint32_t seen[24];
    static int n;
    int i;
    if (!ddg_vert_log || ddg_vert_log < 2)
        return 0;
    for (i = 0; i < n; i++)
        if (seen[i] == va)
            return 0;
    if (n < (int)(sizeof seen / sizeof *seen))
        seen[n++] = va;
    return 1;
}
static unsigned long ddg_n_feedback;
static int ddg_tex_dup;
/* Per-batch blend state, or the old fixed SRC_ALPHA / ONE_MINUS_SRC_ALPHA for
 * every blended batch (DAH_GPU_BLEND_STATE=0).
 *
 * The per-batch mapping is the faithful one -- it is what the CPU rasterizer
 * uses, and the title really does ask for additive (ONE / ONE) on some passes.
 * Forcing SRC_ALPHA on those is not a neutral simplification: a pass that adds
 * black leaves the frame alone, but the same pass alpha-blended overwrites it
 * with black, and the whole scene disappears behind the stage-0 content. That
 * is why the old fixed state now looks *better* than it should and worse than
 * this one. */
static int ddg_blend_state = 1;
static unsigned long long ddg_n_batch, ddg_n_t1, ddg_n_t2, ddg_n_t3;
static int ddg_bc_raw;
static const char *ddg_tex_raw;
static int ddg_tex_raw_n;
static int ddg_tex_pattern;   /* upload a synthetic gradient instead of guest bytes */
/* Removed switches, and why:
 *   DAH_GPU_TEX_SYNC waited for the upload submit before returning, on the
 *   theory that the copy had to finish before the pass that samples it. It made
 *   no difference because a host-side wait is not a Vulkan execution
 *   dependency, and the uploads no longer live in their own submits. */
static int ddg_uv_debug;
static unsigned ddg_tex_max;          /* 0 = no limit; larger textures are skipped */
static unsigned ddg_force_clear;
static int ddg_force_clear_set;

static int ddg_env(const char *name)
{
    const char *v = getenv(name);
    return v && v[0] && v[0] != '0';
}

/* A failed submit is how a lost device shows up here, and the draw path submits
 * thousands of times, so report the first one and then every 200th. */
static void ddg_submit_fail(const char *where)
{
    static unsigned long n;
    if ((n++ % 200) == 0)
        DDG_LOG("submit failed at %s (#%lu): %s\n", where, n, SDL_GetError());
}

/* --------------------------------------------------------------- shader build */

/* Uniform buffers the next ddg_compile() declares (SDL wants the count). Each thread its own:
 * dah_gpu_warm.c compiles ahead on another. */
static _Thread_local int ddg_compile_ubos;

#if defined(DAH_HAVE_SPIRV_CROSS)
/* SPIR-V to MSL for SDL's Metal driver (docs/macos-build-plan.md, phase 4).
 *
 * Our GLSL follows SDL's Vulkan layout: samplers in set 0 (vertex) or 2
 * (fragment), uniform buffers in set 1 or 3, bindings from 0 in order. SDL's
 * Metal driver numbers each kind per stage from 0 instead -- sampler n is
 * [[texture(n)]] and [[sampler(n)]], uniform buffer n is [[buffer(n)]] -- so
 * binding n maps to index n and only the set is dropped. Vertex inputs stay
 * [[stage_in]] attributes; SDL's vertex descriptor supplies them.
 *
 * Returns malloc'd MSL source and the entry point SPIRV-Cross renamed main to
 * (MSL reserves "main"), or NULL with the reason logged. */
static char *ddg_spirv_to_msl(const uint32_t *spv, size_t words,
                              SDL_GPUShaderStage stage, int samplers, int ubos,
                              char *entry, size_t entry_size)
{
    spvc_context ctx = NULL;
    spvc_parsed_ir ir = NULL;
    spvc_compiler comp = NULL;
    spvc_compiler_options opts = NULL;
    const char *msl = NULL, *ep;
    SpvExecutionModel model = stage == SDL_GPU_SHADERSTAGE_VERTEX
        ? SpvExecutionModelVertex : SpvExecutionModelFragment;
    unsigned set_tex = stage == SDL_GPU_SHADERSTAGE_VERTEX ? 0u : 2u;
    char *out = NULL;
    int i;

    if (spvc_context_create(&ctx) != SPVC_SUCCESS)
        return NULL;
    if (spvc_context_parse_spirv(ctx, spv, words, &ir) != SPVC_SUCCESS ||
        spvc_context_create_compiler(ctx, SPVC_BACKEND_MSL, ir,
                                     SPVC_CAPTURE_MODE_TAKE_OWNERSHIP, &comp) != SPVC_SUCCESS ||
        spvc_compiler_create_compiler_options(comp, &opts) != SPVC_SUCCESS)
        goto fail;
    /* MSL 2.1: macOS 10.14 and later, every Apple Silicon Mac. */
    spvc_compiler_options_set_uint(opts, SPVC_COMPILER_OPTION_MSL_VERSION,
                                   SPVC_MAKE_MSL_VERSION(2, 1, 0));
    spvc_compiler_options_set_uint(opts, SPVC_COMPILER_OPTION_MSL_PLATFORM,
                                   SPVC_MSL_PLATFORM_MACOS);
    if (spvc_compiler_install_compiler_options(comp, opts) != SPVC_SUCCESS)
        goto fail;
    for (i = 0; i < samplers; i++) {
        spvc_msl_resource_binding b;
        spvc_msl_resource_binding_init(&b);
        b.stage = model;
        b.desc_set = set_tex;
        b.binding = (unsigned)i;
        b.msl_texture = b.msl_sampler = (unsigned)i;
        spvc_compiler_msl_add_resource_binding(comp, &b);
    }
    for (i = 0; i < ubos; i++) {
        spvc_msl_resource_binding b;
        spvc_msl_resource_binding_init(&b);
        b.stage = model;
        b.desc_set = set_tex + 1u;
        b.binding = (unsigned)i;
        b.msl_buffer = (unsigned)i;
        spvc_compiler_msl_add_resource_binding(comp, &b);
    }
    if (spvc_compiler_compile(comp, &msl) != SPVC_SUCCESS)
        goto fail;
    ep = spvc_compiler_get_cleansed_entry_point_name(comp, "main", model);
    snprintf(entry, entry_size, "%s", ep ? ep : "main0");
    out = (char *)malloc(strlen(msl) + 1);
    if (out)
        strcpy(out, msl);
    spvc_context_destroy(ctx);
    return out;
fail:
    DDG_LOG("SPIR-V to MSL failed: %s\n", ctx ? spvc_context_get_last_error_string(ctx) : "no context");
    if (ctx)
        spvc_context_destroy(ctx);
    return NULL;
}

/* DAH_GPU_MSL_CHECK=1: translate every shader to MSL even on a SPIR-V device
 * and count failures, so the translation is checked on Linux before there is
 * a Mac. DAH_GPU_MSL_DUMP=<dir> also writes each one there as NNN.metal. */
static unsigned ddg_msl_checked, ddg_msl_failed;
static void ddg_msl_check(const uint32_t *spv, size_t words, SDL_GPUShaderStage stage,
                          int samplers, int ubos)
{
    static int on = -1;
    const char *dir;
    char entry[64], *msl;
    if (on < 0)
        on = ddg_env("DAH_GPU_MSL_CHECK") || getenv("DAH_GPU_MSL_DUMP");
    if (!on)
        return;
    msl = ddg_spirv_to_msl(spv, words, stage, samplers, ubos, entry, sizeof entry);
    ddg_msl_checked++;
    if (!msl)
        ddg_msl_failed++;
    dir = getenv("DAH_GPU_MSL_DUMP");
    if (msl && dir && *dir) {
        char path[512];
        FILE *f;
        snprintf(path, sizeof path, "%s/%03u_%s.metal", dir, ddg_msl_checked,
                 stage == SDL_GPU_SHADERSTAGE_VERTEX ? "vert" : "frag");
        if ((f = fopen(path, "w"))) {
            fputs(msl, f);
            fclose(f);
        }
    }
    if (ddg_msl_checked <= 3 || (ddg_msl_checked & (ddg_msl_checked - 1)) == 0 || !msl)
        DDG_LOG("MSL check: %u shaders translated, %u failed\n",
                ddg_msl_checked, ddg_msl_failed);
    free(msl);
}
#endif

static int ddg_compile(SDL_GPUShaderStage stage, const char *src, int samplers,
                       SDL_GPUShader **out)
{
    glslang_input_t in = {
        .language = GLSLANG_SOURCE_GLSL,
        .stage = stage == SDL_GPU_SHADERSTAGE_VERTEX ? GLSLANG_STAGE_VERTEX
                                                    : GLSLANG_STAGE_FRAGMENT,
        .client = GLSLANG_CLIENT_VULKAN,
        .client_version = GLSLANG_TARGET_VULKAN_1_0,
        .target_language = GLSLANG_TARGET_SPV,
        .target_language_version = GLSLANG_TARGET_SPV_1_0,
        .code = src,
        .default_version = 450,
        .default_profile = GLSLANG_NO_PROFILE,
        .force_default_version_and_profile = false,
        .forward_compatible = false,
        .messages = GLSLANG_MSG_DEFAULT_BIT,
        .resource = glslang_default_resource(),
    };
    glslang_shader_t *sh;
    glslang_program_t *pr;
    SDL_GPUShader *shader = NULL;
    size_t words = 0;

    glslang_initialize_process();
    sh = glslang_shader_create(&in);
    if (!glslang_shader_preprocess(sh, &in) || !glslang_shader_parse(sh, &in)) {
        DDG_LOG("shader failed to parse:\n%s\n", glslang_shader_get_info_log(sh));
        glslang_shader_delete(sh);
        return 0;
    }
    pr = glslang_program_create();
    glslang_program_add_shader(pr, sh);
    if (!glslang_program_link(pr, GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT)) {
        DDG_LOG("shader failed to link:\n%s\n", glslang_program_get_info_log(pr));
        glslang_program_delete(pr);
        glslang_shader_delete(sh);
        return 0;
    }
    glslang_program_SPIRV_generate(pr, in.stage);
    words = glslang_program_SPIRV_get_size(pr);
    {
        uint32_t *spv = (uint32_t *)malloc(words * sizeof *spv);
        if (spv) {
            SDL_GPUShaderCreateInfo ci;
            glslang_program_SPIRV_get(pr, spv);
            memset(&ci, 0, sizeof ci);
            ci.code = (const Uint8 *)spv;
            ci.code_size = words * sizeof(uint32_t);
            ci.entrypoint = "main";
            ci.format = SDL_GPU_SHADERFORMAT_SPIRV;
            ci.stage = stage;
            /* Must match what the stage actually samples. SDL checks the
             * pipeline's declared sampler count against the bindings made in
             * the pass (SDL_GPU_CheckGraphicsBindings) and a mismatch is a
             * release assert -- with asserts ignored it walks off the end of
             * the binding table and segfaults. Declaring a sampler the stage
             * never uses is enough to trip it. */
            ci.num_samplers = (Uint32)samplers;
            ci.num_uniform_buffers = (Uint32)ddg_compile_ubos;
#if defined(DAH_HAVE_SPIRV_CROSS)
            ddg_msl_check(spv, words, stage, samplers, ddg_compile_ubos);
            if (!(SDL_GetGPUShaderFormats(ddg_dev) & SDL_GPU_SHADERFORMAT_SPIRV) &&
                (SDL_GetGPUShaderFormats(ddg_dev) & SDL_GPU_SHADERFORMAT_MSL)) {
                /* Metal: the same shader, translated. */
                char entry[64];
                char *msl = ddg_spirv_to_msl(spv, words, stage, samplers,
                                             ddg_compile_ubos, entry, sizeof entry);
                if (msl) {
                    ci.code = (const Uint8 *)msl;
                    ci.code_size = strlen(msl);
                    ci.entrypoint = entry;
                    ci.format = SDL_GPU_SHADERFORMAT_MSL;
                    shader = SDL_CreateGPUShader(ddg_dev, &ci);
                    free(msl);
                }
                free(spv);
                spv = NULL;
            }
            if (spv)
#endif
            shader = SDL_CreateGPUShader(ddg_dev, &ci);
            free(spv);
        }
    }
    glslang_program_delete(pr);
    glslang_shader_delete(sh);
    if (!shader) {
        DDG_LOG("SDL_CreateGPUShader failed: %s\n", SDL_GetError());
        return 0;
    }
    *out = shader;
    return 1;
}

/* -------------------------------------------------------------- pipeline build */

/* Blend state, taken from the batch instead of assumed.
 *
 * Every blended batch used to get SRC_ALPHA / ONE_MINUS_SRC_ALPHA / ADD, which
 * is the NV2A default and right for the HUD, but the title also draws additive
 * passes (measured here: src=1 dst=1, i.e. ONE / ONE) and those were being
 * composited as ordinary alpha blends. The executor's blend_factor() in
 * nv2a_pb_exec.c is the ground truth for the encoding; SDL's factors are the
 * same OpenGL values but listed in a different order, so the mapping is a
 * table rather than an offset.
 *
 * Distinct triples are rare -- a handful per title -- so they get an index and
 * the pipeline cache keys on that. */
#define DDG_BLEND_MAX 24
static struct { uint32_t src, dst, eq; int n; int uses_const; } ddg_blend[DDG_BLEND_MAX];
static int ddg_blend_n = 1;

/* Slot 1 is the historical SRC_ALPHA / ONE_MINUS_SRC_ALPHA / ADD, and it has to
 * be seeded: with DAH_GPU_BLEND_STATE off, ddg_blend_index is never called, and
 * a zeroed slot would map to ZERO / ZERO and paint every blended batch black. */
static void ddg_blend_seed(void)
{
    ddg_blend[1].src = 0x0302;         /* NV_BLEND_SRC_ALPHA           */
    ddg_blend[1].dst = 0x0303;         /* NV_BLEND_ONE_MINUS_SRC_ALPHA */
    ddg_blend[1].eq  = 0x8006;         /* GL_FUNC_ADD                  */
    ddg_blend[1].n   = 1;
}

static SDL_GPUBlendFactor ddg_blend_factor(uint32_t f)
{
    switch (f) {
    case 0x0000: return SDL_GPU_BLENDFACTOR_ZERO;
    case 0x0001: return SDL_GPU_BLENDFACTOR_ONE;
    case 0x0300: return SDL_GPU_BLENDFACTOR_SRC_COLOR;
    case 0x0301: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
    case 0x0302: return SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    case 0x0303: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    case 0x0304: return SDL_GPU_BLENDFACTOR_DST_ALPHA;
    case 0x0305: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
    case 0x0306: return SDL_GPU_BLENDFACTOR_DST_COLOR;
    case 0x0307: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR;
    case 0x0308: return SDL_GPU_BLENDFACTOR_SRC_ALPHA_SATURATE;
    case 0x8001: return SDL_GPU_BLENDFACTOR_CONSTANT_COLOR;
    case 0x8002: return SDL_GPU_BLENDFACTOR_ONE_MINUS_CONSTANT_COLOR;
    default:     return SDL_GPU_BLENDFACTOR_INVALID;
    }
}

static SDL_GPUBlendOp ddg_blend_op(uint32_t e)
{
    switch (e) {
    case 0x800A: return SDL_GPU_BLENDOP_SUBTRACT;         /* GL_FUNC_SUBTRACT        */
    case 0x800B: return SDL_GPU_BLENDOP_REVERSE_SUBTRACT; /* GL_FUNC_REVERSE_SUBTRACT*/
    case 0x8008: return SDL_GPU_BLENDOP_MIN;              /* GL_MIN                  */
    case 0x8009: return SDL_GPU_BLENDOP_MAX;              /* GL_MAX                  */
    default:     return SDL_GPU_BLENDOP_ADD;              /* GL_FUNC_ADD and unknowns */
    }
}

/* Index 0 means "do not blend"; real states start at 1. Returns -1 when the
 * factors are ones SDL cannot express, and the caller draws those unblended
 * rather than with a guess. */
static int ddg_blend_index(const Nv2aRenderState *st)
{
    int i;

    if (!st || !st->blend_enable)
        return 0;
    if (ddg_blend_factor(st->blend_src) == SDL_GPU_BLENDFACTOR_INVALID ||
        ddg_blend_factor(st->blend_dst) == SDL_GPU_BLENDFACTOR_INVALID)
        return -1;

    for (i = 1; i <= ddg_blend_n; i++)
        if (ddg_blend[i].src == st->blend_src && ddg_blend[i].dst == st->blend_dst
            && ddg_blend[i].eq == st->blend_eq)
            return i;
    if (ddg_blend_n + 1 >= DDG_BLEND_MAX)
        return 1;                       /* out of slots: reuse the first state */
    ddg_blend_n++;
    if (ddg_tex_log)
    DDG_LOG("blend[%d] src=0x%X dst=0x%X eq=0x%X\n", ddg_blend_n,
            st->blend_src, st->blend_dst, st->blend_eq);
    ddg_blend[ddg_blend_n].src = st->blend_src;
    ddg_blend[ddg_blend_n].dst = st->blend_dst;
    ddg_blend[ddg_blend_n].eq  = st->blend_eq;
    ddg_blend[ddg_blend_n].n   = 1;
    ddg_blend[ddg_blend_n].uses_const =
        st->blend_src == 0x8001 || st->blend_src == 0x8002 ||
        st->blend_dst == 0x8001 || st->blend_dst == 0x8002;
    return ddg_blend_n;
}

/* ------------------------------------------------------------------------
 * Register combiner -> GLSL.
 *
 * NV2A does not combine texture stages with a fixed rule. The title writes a
 * program into the ICW/OCW registers -- up to eight general stages, each
 * computing A*B + C*D from a 16-entry register file with per-input mapping and
 * per-output scale/bias, then a final combiner -- and that program is what
 * produces the pixel. nv2a_combiner.c already interprets it for the CPU
 * rasteriser; this emits the same arithmetic as GLSL so the GPU agrees.
 *
 * It mirrors nv2a_rc_eval statement for statement rather than approximating it:
 * matching the CPU path is the whole point, and the CPU path is what looks
 * right. Constants are baked into the source instead of passed as uniforms --
 * the program is constant for a batch and the pipeline is cached per program
 * anyway, so a uniform would only add plumbing.
 *
 * Two inputs the vertex path does not carry yet: v1 (secondary vertex colour)
 * is aliased to v0 and fog reads as zero. A program that leans on either will
 * be wrong, and the log says which one it was.
 * ---------------------------------------------------------------------- */

#define DDG_RC_SRC_MAX 24576
#define DDG_RC_PIPE_MAX 4096

typedef struct {
    uint32_t hash;
    SDL_GPUGraphicsPipeline *pipe;
    SDL_GPUShader *fs;
} DdgRcPipe;

static DdgRcPipe ddg_rc_pipes[DDG_RC_PIPE_MAX];
/* Open-addressed index over ddg_rc_pipes by hash: slot holds entry + 1. */
#define DDG_RC_SLOTS (DDG_RC_PIPE_MAX * 2)
static int ddg_rc_slot[DDG_RC_SLOTS];
static int ddg_rc_find(uint32_t h)
{
    uint32_t k = (h * 2654435761u) % DDG_RC_SLOTS;
    for (;; k = (k + 1) % DDG_RC_SLOTS) {
        int e = ddg_rc_slot[k] - 1;
        if (e < 0)
            return -1;
        if (ddg_rc_pipes[e].hash == h)
            return e;
    }
}
static void ddg_rc_index(uint32_t h, int e)
{
    uint32_t k = (h * 2654435761u) % DDG_RC_SLOTS;
    while (ddg_rc_slot[k])
        k = (k + 1) % DDG_RC_SLOTS;
    ddg_rc_slot[k] = e + 1;
}
static int ddg_rc_n;
/* The register combiner, emitted as GLSL. On by default: it is what the CPU
 * rasteriser does, and on the title screen it is measurably better than the
 * guessed combine -- the saucer, console and text come out as objects instead
 * of static. DAH_GPU_COMBINE_RC=0 falls back to the guessed multi-stage shader
 * for comparison. */
static int ddg_rc_enable = 1;
/* Perspective-correct interpolation (see the vertex packing); DAH_GPU_PERSP=0
 * restores w = 1 for comparison. */
static int ddg_persp = 1;
/* v1 (secondary vertex colour) is a vertex-shader output and never reaches a
 * back end. Zero is the default because the final combiner on this title is
 * clamp(v1 + r0): aliasing v1 to v0 adds the vertex colour twice and washes
 * the picture out. DAH_GPU_V1=1 restores the alias for comparison. */
static int ddg_v1_alias;
/* Diagnostic: emit v0 as white so the texture shows with no vertex colour
 * multiplied in. If a map that is vivid on the CPU comes out grey on the GPU,
 * this says whether the vertex colour is what greyed it. */
static int ddg_v0_white;
static int ddg_rc_log;

static uint32_t ddg_rc_hash(const Nv2aCombiner *rc)
{
    const uint8_t *p = (const uint8_t *)rc;
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < sizeof *rc; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h ? h : 1u;
}

#include "dah_rc_glsl.h"

/* The title's depth function arrives as a GL enum and was only ever logged --
 * compare_op was hardcoded to LESS_OR_EQUAL, which happens to be what this title
 * uses, so any other function would have been silently wrong. Map it, and fold it
 * into the pipeline key so two different functions cannot share a pipeline. */
/* NV2A alpha test. SDL_GPU has no fixed-function alpha test, so it has to be a
 * discard in the fragment shader. This title sets it on every batch sampled
 * (atest=1, afunc=0x204 GL_GREATER, aref 1 or 64), and ignoring it means texels
 * that should have been thrown away are blended instead -- which is exactly the
 * shape of "the frame comes out grey where it should show sky through".
 * Emits the test for the value about to be written. */
static int ddg_atest_enable = 1, ddg_atest_on = 1;
static uint32_t ddg_atest_func = 0x207, ddg_atest_ref = 0;

/* What the combiner shader takes as parameters: its 18 constant colours, then the
 * alpha reference (dah_rc_glsl.h). As literals in the shader, every new colour of a
 * fade or a flash was a new shader and pipeline, made in the middle of a frame: a
 * quarter of a second each on a Quest 2, and a third of a play session in all.
 * DAH_GPU_RC_BAKED=1 is the old way, to compare. */
static struct { float rc[18][4], aref[4]; } ddg_rc_push;
static int ddg_rc_push_on, ddg_rc_baked;

/* Alpha to coverage for the draw at hand: a GREATER/GEQUAL test, not blended (a
 * blended draw's alpha is its blend factor). */
static int ddg_a2c_for(int blend)
{
    return ddg_a2c && ddg_samples != SDL_GPU_SAMPLECOUNT_1 && !blend
        && ddg_atest_enable && ddg_atest_on
        && (ddg_atest_func == 0x204 || ddg_atest_func == 0x206);
}
static uint32_t ddg_force_ref, ddg_force_func;


/* NV2A cull_face is GL_FRONT_AND_BACK 0x0408, GL_FRONT 0x0404, GL_BACK 0x0405. */
/* Measured on the title screen, one switch at a time against the HEAD baseline
 * (mean 0.0998, px(256,240) = (216,198,185)):
 *
 *   cull=0 dw=0 face=0   0.0999  (216,198,186)   == HEAD
 *   cull=0 dw=1 face=0   0.0999  (216,198,186)   depth-write: neutral
 *   cull=0 dw=0 face=1   0.0999  (213,195,183)   front-face: neutral
 *   cull=1 dw=0 face=0   0.0733  (213,196,183)   culling: DARKENS
 *   cull=1 face=1 (CCW)  0.0759  (  6,  3,  0)   culling: DARKENS
 *   cull=1 face=2 (CW)   0.0759  (  6,  3,  0)   culling: DARKENS
 *
 * depth-write and front-face are therefore honoured: strictly more faithful than
 * hardcoding, and measurably free. Culling is not, and the reason is a winding
 * convention rather than a bug in the switch. Every batch here sets cull_enable
 * with cull_face = GL_BACK, and honouring it drops the frame mean by a quarter --
 * faces that should be visible get culled, so the triangle winding the toolkit
 * hands us is the reverse of what SDL_GPU takes as front-facing. Resolve that
 * convention and this can be turned on; until then no-culling is the correct
 * default, not a shortcut.
 *
 * And it is not simply reversed. Forcing front-face clockwise gives the same
 * frame as counter-clockwise, to four decimals -- if the winding were uniformly
 * backwards, flipping the convention would restore it. It does not, so the
 * arriving triangles are wound inconsistently and either convention culls a
 * slice of the scene. Fixing this means normalising winding upstream in the
 * toolkit's vertex path, not choosing a flag here.
 *
 * The switches themselves are worth a note: ddg_env() returns 0 for both "unset"
 * and "set to 0", so gating a default on it silently turns an explicit 0 back
 * into the default. Every "off" measurement taken through that ternary was
 * actually running with the feature on. Presence of the variable decides; its
 * value selects.
 */
static int ddg_cull_on = 0, ddg_dw_on = 1, ddg_face_on = 1, ddg_pipe_nocache = 0;
static uint32_t ddg_cull_enable, ddg_cull_face = 0x0408u, ddg_front_ccw = 1;
static uint32_t ddg_depth_write = 1;

static SDL_GPUCullMode ddg_cull_mode(void)
{
    if (!ddg_cull_enable || !ddg_cull_on)
        return SDL_GPU_CULLMODE_NONE;
    switch (ddg_cull_face) {
    case 0x0404: return SDL_GPU_CULLMODE_FRONT;
    case 0x0405: return SDL_GPU_CULLMODE_BACK;
    default:     return SDL_GPU_CULLMODE_NONE;
    }
}

/* NV2A's per-channel write mask, 0 meaning "unset, write everything". */
static uint32_t ddg_color_mask = 0x01010101u;

/* Four bits, one per channel, 15 = all channels written. Used both to decide
 * whether a mask is needed at all and as the pipeline-key slot for it. */
static int ddg_mask_code(void)
{
    uint32_t m = ddg_color_mask;
    /* 0 is a real mask -- no colour at all, as a depth-only pre-pass sets it
     * (the CPU path agrees, nv2a_pb_exec.c put_pixel). It used to map to 15,
     * all channels, so those passes painted colour they were told not to. */
    if (m == 0x01010101u)
        return 15;
    return ((m & 0x00010000u) ? 1 : 0) | ((m & 0x00000100u) ? 2 : 0)
         | ((m & 0x00000001u) ? 4 : 0) | ((m & 0x01000000u) ? 8 : 0);
}

static SDL_GPUCompareOp ddg_depth_op(uint32_t f)
{
    switch (f) {
    case 0x200: return SDL_GPU_COMPAREOP_NEVER;
    case 0x201: return SDL_GPU_COMPAREOP_LESS;
    case 0x202: return SDL_GPU_COMPAREOP_EQUAL;
    case 0x203: return SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    case 0x204: return SDL_GPU_COMPAREOP_GREATER;
    case 0x205: return SDL_GPU_COMPAREOP_NOT_EQUAL;
    case 0x206: return SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
    case 0x207: return SDL_GPU_COMPAREOP_ALWAYS;
    default:    return SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    }
}

/* Stencil test, per batch. Until 12-04 no draw pipeline enabled it -- and the
 * CPU rasteriser has none either -- so the farm's full-screen shadow overlay
 * (50% dark blue, stencil-tested so it lands only where the title marked)
 * darkened and blue-tinted the WHOLE frame on both paths. NV2A takes GL enums
 * for the function and the operations. DAH_GPU_STENCIL=0 for comparison. */
static int ddg_stencil_on = 1;
/* Which colour surface last drew with each depth buffer, and whether the
 * current batch is a stencil-as-colour write redirected to it (see
 * dah_gpu_draw). */
static struct { uint32_t zeta, color; } ddg_zown[4];
static int ddg_zalias;
/* Key 8 in the window: stencil-as-colour batches redirected into the stencil
 * (finding 17) or skipped, live, for comparison with xemu. Skipped by default;
 * DAH_GPU_ZALIAS=1 starts with them redirected. */
static volatile int ddg_zalias_on = -1;
void dah_gpu_draw_zalias_toggle(void)
{
    ddg_zalias_on = ddg_zalias_on == 0 ? 1 : 0;
    fprintf(stderr, "[GPU] key 8: stencil-as-colour shadow marks %s\n",
            ddg_zalias_on ? "redirected into the stencil" : "skipped");
}
static unsigned long ddg_n_zalias;
static uint32_t ddg_st_en, ddg_st_func = 0x207, ddg_st_ref, ddg_st_fmask = 0xFF,
                ddg_st_wmask = 0xFF, ddg_st_fail = 0x1E00, ddg_st_zfail = 0x1E00,
                ddg_st_zpass = 0x1E00;

static SDL_GPUStencilOp ddg_stencil_op(uint32_t op)
{
    switch (op) {
    case 0x0000: return SDL_GPU_STENCILOP_ZERO;
    case 0x1E01: return SDL_GPU_STENCILOP_REPLACE;
    case 0x1E02: return SDL_GPU_STENCILOP_INCREMENT_AND_CLAMP;
    case 0x1E03: return SDL_GPU_STENCILOP_DECREMENT_AND_CLAMP;
    case 0x150A: return SDL_GPU_STENCILOP_INVERT;
    case 0x8507: return SDL_GPU_STENCILOP_INCREMENT_AND_WRAP;
    case 0x8508: return SDL_GPU_STENCILOP_DECREMENT_AND_WRAP;
    default:     return SDL_GPU_STENCILOP_KEEP;           /* 0x1E00 */
    }
}

static uint32_t ddg_stencil_op_code(uint32_t op)
{
    return (uint32_t)ddg_stencil_op(op) & 7u;
}

/* A batch's vertices as the fixed vertex shader takes them, and a program's 16 inputs. */
static const SDL_GPUVertexBufferDescription ddg_vbd = {
    .slot = 0, .pitch = DDG_VB_STRIDE,
    .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX, .instance_step_rate = 0,
};
static const SDL_GPUVertexAttribute ddg_attrs[9] = {
    { .location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 0 },
    { .location = 1, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 16 },
    { .location = 2, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, .offset = 32 },
    { .location = 3, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 40 },
    { .location = 4, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 56 },
    { .location = 5, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 72 },
    { .location = 6, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 88 },
    { .location = 7, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 104 },
    { .location = 8, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 120 },
};
static const SDL_GPUVertexBufferDescription ddg_pvbd = {
    .slot = 0, .pitch = 16 * 16,
    .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX, .instance_step_rate = 0,
};

static SDL_GPUVertexInputState ddg_layout(int program)
{
    static SDL_GPUVertexAttribute in[16];
    if (!in[1].offset)
        for (Uint32 i = 0; i < 16; i++)
            in[i] = (SDL_GPUVertexAttribute){ .location = i, .buffer_slot = 0,
                .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 16 * i };
    return (SDL_GPUVertexInputState){
        .vertex_buffer_descriptions = program ? &ddg_pvbd : &ddg_vbd, .num_vertex_buffers = 1,
        .vertex_attributes = program ? in : ddg_attrs, .num_vertex_attributes = program ? 16 : 9 };
}

/* ddg_compile for dah_gpu_warm.c, from any thread. */
static int ddg_compile_ahead(SDL_GPUShaderStage stage, const char *src, int samplers, int uniform_buffers,
                             SDL_GPUShader **out)
{
    const int was = ddg_compile_ubos;
    int ok;
    ddg_compile_ubos = uniform_buffers;
    ok = ddg_compile(stage, src, samplers, out);
    ddg_compile_ubos = was;
    return ok;
}

/* Last run's shaders and pipelines, made again on a thread now (dah_gpu_warm.h), in
 * gpu-shaders.bin beside settings.ini. DAH_GPU_WARM=0 turns it off, a path names another file. */
static void ddg_warm_start(void)
{
    char path[4096];
    const char *e = getenv("DAH_GPU_WARM");
    const int off = ddg_rc_baked || (e && !strcmp(e, "0"));
    WarmSetup w = { .device = ddg_dev, .compile = ddg_compile_ahead, .fixed_vertex_shader = ddg_vs,
                    .layout = { ddg_layout(0), ddg_layout(1) }, .samples = ddg_samples };
    if (e && strlen(e) > 1)
        w.path = e;
    else if (!off && dah_paths_data_file("gpu-shaders.bin", path, sizeof path))
        w.path = path;
    /* Raise the number when the shaders' text changes for all of them. */
    w.identity = warm_hash(ddg_vert_src, strlen(ddg_vert_src), 1);
    warm_start(&w);
}

static SDL_GPUGraphicsPipeline *ddg_pipeline(int tex, int blend, int depth,
                                            const Nv2aCombiner *rc)
{
    SDL_GPUColorTargetDescription target;
    SDL_GPUGraphicsPipelineCreateInfo ci;
    SDL_GPUShader *rc_fs = NULL;
    static char rc_src[DDG_RC_SRC_MAX];
    uint32_t rc_hash = 0;
    Uint64 t_new = 0, t_fs = 0;
    uint64_t fullkey, stkey = 0;
    int key, i;

    /* A pass with no depth attachment cannot use a pipeline that declares one,
     * so the switch removes it from the pipeline as well as from the pass. */
    if (ddg_skip_depth)
        depth = 0;
    /* Three bits for the stage count: 4 stages would otherwise land on the same
     * bit as the blend flag and hand a four-sampler batch a one-sampler
     * pipeline, which draws nothing at all. */
    key = (tex < 4 ? tex : 4) | ((blend < 32 ? blend : 0) << 3) | (depth ? 256 : 0)
        | ((tex && ddg_tex_only) ? 512 : 0) | ((tex && ddg_uv_debug) ? 1024 : 0)
        | ((tex && ddg_tex_flat) ? 2048 : 0) | (ddg_col_flat ? 4096 : 0)
        | (depth ? (uint32_t)((ddg_depth_func & 7u) << 13) : 0)
        | (uint32_t)(ddg_mask_code() << 16)
        | (uint32_t)((ddg_cull_enable ? (ddg_cull_face & 3) : 0) << 20)
        | (uint32_t)((ddg_depth_write ? 1 : 0) << 22)
        | (uint32_t)((ddg_front_ccw ? 1 : 0) << 23);

    /* The state above now spans far more bits than the cache array has slots,
     * so the raw key cannot be the index -- indexing with it writes past the end
     * of ddg_pipes, which is undefined and showed up as a segfault only by
     * luck. Hash the key into the array and keep the full value beside the
     * pipeline, so two different states can never be handed the same program.
     * +1 so that key 0 does not read as an empty slot.
     *
     * The slot is found here but NOT claimed here: when the combiner path is
     * taken the function returns from the rc cache below and never stores into
     * ddg_pipes at all, so claiming early leaves a slot whose key is set and
     * whose pipeline is NULL -- and every later batch with that key is handed
     * the NULL back, which the caller treats as fatal. */
    /* Stencil state above bit 31: function, both masks and the three
     * operations are all baked into an SDL pipeline. The reference is not
     * (SDL_SetGPUStencilReference), so it stays out of the key. */
    if (ddg_st_en && !ddg_skip_depth)
        stkey = 1u | ((ddg_st_func & 7u) << 1) | ((ddg_st_fmask & 0xFFu) << 4)
              | ((ddg_st_wmask & 0xFFu) << 12)
              | (ddg_stencil_op_code(ddg_st_fail) << 20)
              | (ddg_stencil_op_code(ddg_st_zfail) << 23)
              | (ddg_stencil_op_code(ddg_st_zpass) << 26);
    fullkey = ((((uint64_t)(uint32_t)key) & 0x7FFFFFFFu) + 1u) | (stkey << 32);
    /* A program batch's pipeline differs in its vertex shader and input layout. */
    if (ddg_prog_vs) {
        fullkey ^= (ddg_prog->program_hash | 1u) * 0x9E3779B97F4A7C15ull;
        if (!fullkey)
            fullkey = 1;
    }
    {
        uint32_t slot = (uint32_t)((fullkey ^ (fullkey >> 29)) * 2654435761u) % DDG_PIPE_MAX;
        int probe;
        key = ddg_pipe_nocache ? -1 : -2;
        if (key == -2) for (probe = 0; probe < DDG_PIPE_MAX; probe++) {
            slot = (slot + (uint32_t)probe) % DDG_PIPE_MAX;
            if (ddg_pipe_keys[slot] == 0) { key = (int)slot; break; }
            if (ddg_pipe_keys[slot] == fullkey)
                return ddg_pipes[slot];
        }
        if (key < 0) {
            static int warned;
            if (!warned) { warned = 1; DDG_LOG("pipeline cache FULL, not caching\n"); }
        }
    }

    /* The combiner path caches on the program itself: two batches with the same
     * program want the same pipeline however they differ elsewhere, and the
     * register block is a better key than anything derived from it. */
    ddg_rc_push_on = 0;
    if (ddg_rc_enable && rc) {
        Nv2aCombiner shape = *rc;
        if (!ddg_rc_baked) {
            dah_rc_glsl_key(rc, &shape);
            dah_rc_glsl_consts(rc, ddg_rc_push.rc);
            ddg_rc_push.aref[0] = (float)ddg_atest_ref;
            ddg_rc_push_on = 1;
        }
        /* An SDL pipeline bakes in blend, depth, cull and write mask, so the
         * fixed-function key has to be part of the cache key. Until 12-04 it
         * was not: the first batch with a given combiner fixed the blend and
         * depth state of every later batch with that combiner
         * (docs/gpu-audit.md finding 13). */
        rc_hash = ddg_rc_hash(&shape) ^ ((uint32_t)fullkey * 0x9E3779B1u)
                  ^ ((uint32_t)(fullkey >> 32) * 0x85EBCA6Bu);
        /* The stage count is baked into the emitted program in exactly the way
         * the alpha test is a few lines below: ddg_rc_emit is handed min(tex,4)
         * and emits that many samplers, and ci.num_samplers is set from the same
         * number. Keying without it means a combiner first seen with two stages
         * caches a two-sampler pipeline, and a later batch with the same combiner
         * but one stage is handed that pipeline back while binding a single
         * sampler. SDL then finds a declared slot with no binding --
         * SDL_GPU_CheckGraphicsBindings, "Missing fragment sampler binding" --
         * and with asserts ignored it walks off the end of the binding table and
         * faults inside libnvidia-eglcore at a fixed offset, at whatever draw
         * number the first one-stage-after-two-stage collision happens to land
         * on. Invisible unless DAH_GPU_DEBUG=1 turns SDL's asserts on.
         */
        rc_hash = rc_hash * 2654435761u ^ (uint32_t)(tex < 4 ? tex : 4) * 40503u;
        if (ddg_prog_vs)
            rc_hash ^= (uint32_t)(ddg_prog->program_hash ^ (ddg_prog->program_hash >> 32))
                       * 0x27D4EB2Fu + 0x165667B1u;
        if (!rc_hash)
            rc_hash = 1;
        /* The alpha test is baked into the emitted program, so it has to be part
         * of what identifies that program: the same combiner with a different
         * reference value is a different shader. */
        if (ddg_atest_enable && ddg_atest_on && ddg_atest_func != 0x207)
            rc_hash = rc_hash * 16777619u ^ (ddg_atest_func * 2654435761u)
                    ^ (ddg_rc_baked ? ddg_atest_ref * 40503u : 0) ^ (ddg_a2c_for(blend) ? 0x5BD1E995u : 0);
        {
            int hit = ddg_rc_find(rc_hash);
            if (hit >= 0 && ddg_rc_pipes[hit].pipe)
                return ddg_rc_pipes[hit].pipe;
        }
        DahRcGlsl ro = { 0, ddg_v0_white, ddg_v1_alias, ddg_atest_enable && ddg_atest_on,
                         ddg_atest_func, ddg_atest_ref, ddg_a2c_for(blend), !ddg_rc_baked };
        if (!dah_rc_glsl(rc, tex < 4 ? tex : 4, &ro, rc_src, sizeof rc_src)) {
            if (ddg_rc_log > 0) {
                ddg_rc_log--;
                DDG_LOG("rc: emit failed or too big (control=0x%08X)\n", rc->control);
            }
            rc_hash = 0;
        }
    }

    memset(&target, 0, sizeof target);
    target.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    target.blend_state.enable_blend = blend ? true : false;
    if (blend > 0) {
        target.blend_state.src_color_blendfactor =
            ddg_blend_factor(ddg_blend[blend].src);
        target.blend_state.dst_color_blendfactor =
            ddg_blend_factor(ddg_blend[blend].dst);
        /* NV2A drives colour and alpha with the same pair here; the executor
         * does the same when the title has not split them. */
        target.blend_state.src_alpha_blendfactor =
            ddg_blend_factor(ddg_blend[blend].src);
        target.blend_state.dst_alpha_blendfactor =
            ddg_blend_factor(ddg_blend[blend].dst);
        target.blend_state.color_blend_op =
            ddg_blend_op(ddg_blend[blend].eq);
        target.blend_state.alpha_blend_op =
            ddg_blend_op(ddg_blend[blend].eq);
    } else {
        target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    }

    /* NV2A packs the write mask as one byte per channel (A 0x01000000, R 0x00010000,
     * G 0x100, B 0x1). Titles use it to keep a pass out of a channel it would
     * otherwise clobber -- writing only alpha to build a mask buffer, for instance.
     * Ignoring it lets such a pass overwrite colour it was never meant to touch. */
    if (ddg_mask_code() == 15) {
        target.blend_state.enable_color_write_mask = false;
    } else {
        target.blend_state.enable_color_write_mask = true;
        target.blend_state.color_write_mask = 0;
        if (ddg_color_mask & 0x00010000u) target.blend_state.color_write_mask |= SDL_GPU_COLORCOMPONENT_R;
        if (ddg_color_mask & 0x00000100u) target.blend_state.color_write_mask |= SDL_GPU_COLORCOMPONENT_G;
        if (ddg_color_mask & 0x00000001u) target.blend_state.color_write_mask |= SDL_GPU_COLORCOMPONENT_B;
        if (ddg_color_mask & 0x01000000u) target.blend_state.color_write_mask |= SDL_GPU_COLORCOMPONENT_A;
    }

    memset(&ci, 0, sizeof ci);
    ci.vertex_shader = ddg_prog_vs ? ddg_prog_vs : ddg_vs;
    if (rc_hash) {
        t_new = SDL_GetTicksNS();
        rc_fs = warm_shader(SDL_GPU_SHADERSTAGE_FRAGMENT, rc_src, tex < 4 ? tex : 4, !ddg_rc_baked);
        t_fs = SDL_GetTicksNS();
        if (!rc_fs) {
            if (ddg_rc_log > 0) {
                ddg_rc_log--;
                DDG_LOG("rc: GLSL did not compile (control=0x%08X)\n", rc->control);
                fputs(rc_src, stderr);
            }
            rc_hash = 0;
        } else {
            if (ddg_rc_log > 0) {
                ddg_rc_log--;
                DDG_LOG("rc: compiled control=0x%08X stages=%u\n",
                        rc->control, rc->control & 0xFF);
                fputs(rc_src, stderr);
            }
            ci.fragment_shader = rc_fs;
        }
    }
    if (!rc_hash)
        ci.fragment_shader = ddg_col_flat ? ddg_fs_col
                     : !tex ? ddg_fs_plain
                     : ddg_tex_flat ? ddg_fs_flat
                     : ddg_uv_debug ? ddg_fs_uv
                     : ddg_tex_only ? ddg_fs_texonly
                     : tex >= 4 ? ddg_fs_tex4
                     : tex == 3 ? ddg_fs_tex3
                     : tex == 2 ? ddg_fs_tex2 : ddg_fs_tex;
    ci.vertex_input_state = ddg_layout(ddg_prog_vs != NULL);
    ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    /* Culling and depth-write were both hardcoded and both vary on this title:
     * cull_enable is set on every batch sampled, and depth_write is 0 on some
     * batches that still have depth testing on -- those were writing depth they
     * were told not to, corrupting the test for everything drawn later. */
    ci.rasterizer_state.cull_mode = ddg_cull_mode();
    ci.rasterizer_state.front_face = ddg_front_ccw
        ? SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE : SDL_GPU_FRONTFACE_CLOCKWISE;
    ci.rasterizer_state.enable_depth_clip = false;
    ci.depth_stencil_state.enable_depth_test = depth ? true : false;
    ci.depth_stencil_state.enable_depth_write =
        (depth && (!ddg_dw_on || ddg_depth_write)) ? true : false;
    ci.depth_stencil_state.compare_op = depth ? ddg_depth_op(ddg_depth_func)
                                              : SDL_GPU_COMPAREOP_ALWAYS;
    if (stkey) {
        SDL_GPUStencilOpState so = {
            .fail_op = ddg_stencil_op(ddg_st_fail),
            .pass_op = ddg_stencil_op(ddg_st_zpass),
            .depth_fail_op = ddg_stencil_op(ddg_st_zfail),
            .compare_op = ddg_depth_op(ddg_st_func),
        };
        ci.depth_stencil_state.enable_stencil_test = true;
        ci.depth_stencil_state.front_stencil_state = so;
        ci.depth_stencil_state.back_stencil_state = so;
        ci.depth_stencil_state.compare_mask = (Uint8)ddg_st_fmask;
        ci.depth_stencil_state.write_mask = (Uint8)ddg_st_wmask;
    }
    ci.target_info.color_target_descriptions = &target;
    ci.target_info.num_color_targets = 1;
    ci.target_info.depth_stencil_format = ddg_skip_depth
        ? SDL_GPU_TEXTUREFORMAT_INVALID : ddg_depth_fmt;
    ci.target_info.has_depth_stencil_target = ddg_skip_depth ? false : true;
    ci.multisample_state.sample_count = ddg_samples;
    ci.multisample_state.enable_alpha_to_coverage = rc_hash && ddg_a2c_for(blend);

    if (rc_hash) {
        if (ddg_rc_n < DDG_RC_PIPE_MAX) {
            ddg_rc_pipes[ddg_rc_n].hash = rc_hash;
            ddg_rc_pipes[ddg_rc_n].fs = rc_fs;
            ddg_rc_pipes[ddg_rc_n].pipe = warm_pipeline(&ci, ddg_prog_vs != NULL);
            ddg_rc_index(rc_hash, ddg_rc_n);
            ddg_rc_n++;
            {
                Uint64 now = SDL_GetTicksNS();
                if (now - t_new > 20000000u)    /* longer than a display frame: it was seen */
                    DDG_LOG("made pipeline %d in a frame: shader %.0f ms, pipeline %.0f ms\n",
                            ddg_rc_n, (t_fs - t_new) / 1e6, (now - t_fs) / 1e6);
            }
            if (!ddg_rc_pipes[ddg_rc_n - 1].pipe)
                DDG_LOG("rc pipeline failed (tex=%d blend=%d depth=%d cull=%d dw=%u "
                        "mask=%d): %s\n", tex, blend, depth, (int)ddg_cull_mode(),
                        ddg_depth_write, ddg_mask_code(), SDL_GetError());
            return ddg_rc_pipes[ddg_rc_n - 1].pipe;
        }
        /* Full. Returning ddg_rc_pipes[ddg_rc_n-1] here used to hand back whatever
         * program happened to be stored last -- a silently wrong combiner with no
         * error to see. Returning NULL is worse: the caller treats a NULL pipeline
         * as fatal and stops all GPU drawing. Degrade to the fixed shader instead,
         * which is the same thing that happens when the emitter cannot translate a
         * program at all. */
        static int warned;
        if (!warned++)
            DDG_LOG("rc pipe cache FULL (%d) -- falling back to the fixed shader\n",
                    DDG_RC_PIPE_MAX);
        rc_hash = 0;
    }

    SDL_GPUGraphicsPipeline *pipe = SDL_CreateGPUGraphicsPipeline(ddg_dev, &ci);
    if (key >= 0 && pipe) {
        ddg_pipes[key] = pipe;
        ddg_pipe_keys[key] = fullkey;
    }
    if (pipe && ddg_pipe_log > 0) {
        ddg_pipe_log--;
        DDG_LOG("pipe key=%d tex=%d blendidx=%d src=%u dst=%u eq=%u depth=%d ok\n",
                key, tex, blend, ddg_blend[blend].src, ddg_blend[blend].dst,
                ddg_blend[blend].eq, depth);
    }
    if (!pipe)
        DDG_LOG("pipeline tex=%d blend=%d depth=%d failed: %s\n", tex, blend, depth,
                SDL_GetError());
    return pipe;
}

/* ------------------------------------------------------------------- targets */

/* One render target per GUEST BACK BUFFER, not one per size.
 *
 * The title double buffers: it flips between two front-buffer addresses
 * (measured here: 0x80204000 and 0x80330000, both 640x480). Keying the target on
 * size alone merged both into one texture, so a flip stopped marking the end of
 * a complete frame -- the snapshot taken at flip caught whichever passes had run
 * since the last flip, which is why only the HUD text survived and the 3D scene
 * did not. Keying on the surface address lets the flip name the buffer it is
 * presenting and get exactly that one back.
 *
 * Targets are kept, never released: the window thread may still be reading one,
 * and a cross-thread release of an in-flight texture is what took the device out
 * last time. Distinct (address, size) pairs are few, so this stays bounded. */
static int ddg_targets(uint32_t va, uint32_t w, uint32_t h)
{
    va |= ddg_eye;
    SDL_GPUTextureCreateInfo ti;
    int i;

    if (ddg_rt && ddg_rt_va == va && ddg_rt_w >= w && ddg_rt_h >= h
        && (ddg_skip_depth || ddg_depth)) {
        if (ddg_cur_idx >= 0)
            ddg_rts[ddg_cur_idx].last_use = ++ddg_rt_tick;
        return 1;
    }
    ddg_rt_tick++;
    for (i = 0; i < ddg_rt_n; i++)
        if (ddg_rts[i].va == va && ddg_rts[i].rt && ddg_rts[i].w >= w && ddg_rts[i].h >= h) {
            ddg_rt = ddg_rts[i].rt; ddg_depth = ddg_rts[i].depth; ddg_ms = ddg_rts[i].ms;
            ddg_rt_va = va; ddg_rt_w = ddg_rts[i].w; ddg_rt_h = ddg_rts[i].h;
            ddg_open_cur = &ddg_rts[i].open;
            ddg_rts[i].draws++;
            ddg_rts[i].last_use = ddg_rt_tick;
            ddg_cur_idx = i;
            return 1;
        }
    /* No slot holds this surface at this size. One target per ADDRESS: the
     * caller passes the whole-buffer size (clip origin + clip size), so the
     * 55x32, 120x107, 574x25... "surfaces" this title used to produce at its
     * back-buffer addresses were HUD clips of the back buffer itself
     * (docs/gpu-audit.md findings 6 and 8). Order: regrow the slot already at
     * this address, else a free slot, else the least recently used.
     * This used to refuse instead once 8 slots were taken, and every draw to the
     * new surface was dropped -- 299,534 refusals in one farm session
     * (docs/gpu-audit.md finding 2). The SDL3 toolkit evicts LRU the same way
     * (sdlgpu_surface.inc.c).
     *
     * Releasing is safe here: this runs on the executor thread, the only one
     * that touches these textures (the window thread blits its own copy,
     * s_fb_tex, filled from the CPU snapshot), and ddg_retire_texture defers
     * the release until the GPU has finished the frames that used them.
     *
     * What is lost: an evicted surface's contents. Unlike the toolkit we do not
     * download it to guest RAM first, so a later read of that surface as a
     * texture sees guest memory. Counted in ddg_n_rt_evict. */
    {
        int slot = -1;
        /* Same address, but the clip now reaches further than the target:
         * regrow it in place to the union. Contents are lost once, on growth;
         * sizes settle in the first frames. */
        for (i = 0; i < ddg_rt_n; i++)
            if (ddg_rts[i].va == va && ddg_rts[i].rt) {
                slot = i;
                if (ddg_rts[i].w > w) w = ddg_rts[i].w;
                if (ddg_rts[i].h > h) h = ddg_rts[i].h;
                break;
            }
        if (slot < 0 && ddg_rt_n < DDG_RT_USED)
            slot = ddg_rt_n++;
        if (slot < 0) {
            slot = 0;
            for (i = 1; i < ddg_rt_n; i++)
                if (ddg_rts[i].last_use < ddg_rts[slot].last_use)
                    slot = i;
        }
        if (ddg_rts[slot].rt && ddg_rts[slot].va == va) {
            DDG_LOG("surface 0x%08X grows %ux%u -> %ux%u\n", va,
                    ddg_rts[slot].w, ddg_rts[slot].h, w, h);
            if (ddg_rts[slot].rt == ddg_rt) ddg_rt = NULL;
            if (ddg_rts[slot].depth == ddg_depth) ddg_depth = NULL;
            if (ddg_rts[slot].ms == ddg_ms) ddg_ms = NULL;
            ddg_retire_texture(ddg_rts[slot].rt);
            ddg_retire_texture(ddg_rts[slot].depth);
            if (ddg_rts[slot].ms) ddg_retire_texture(ddg_rts[slot].ms);
        } else if (ddg_rts[slot].rt) {
            if (ddg_n_rt_evict++ < 16)
                DDG_LOG("surface slot %d: 0x%08X %ux%u (last used %lu calls ago) "
                        "-> 0x%08X %ux%u\n", slot, ddg_rts[slot].va,
                        ddg_rts[slot].w, ddg_rts[slot].h,
                        ddg_rt_tick - ddg_rts[slot].last_use, va, w, h);
            if (ddg_rts[slot].rt == ddg_rt) ddg_rt = NULL;
            if (ddg_rts[slot].depth == ddg_depth) ddg_depth = NULL;
            if (ddg_rts[slot].ms == ddg_ms) ddg_ms = NULL;
            ddg_retire_texture(ddg_rts[slot].rt);
            ddg_retire_texture(ddg_rts[slot].depth);
            if (ddg_rts[slot].ms) ddg_retire_texture(ddg_rts[slot].ms);
        }
        memset(&ddg_rts[slot], 0, sizeof ddg_rts[slot]);
        ddg_cur_idx = slot;
    }
    ddg_rt = NULL; ddg_depth = NULL; ddg_ms = NULL;

    memset(&ti, 0, sizeof ti);
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = w * ddg_scale; ti.height = h * ddg_scale;
    ti.layer_count_or_depth = 1; ti.num_levels = 1;
    ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    ddg_rt = SDL_CreateGPUTexture(ddg_dev, &ti);
    if (!ddg_rt) {
        DDG_LOG("render target %ux%u failed: %s\n", w, h, SDL_GetError());
        return 0;
    }
    if (ddg_samples != SDL_GPU_SAMPLECOUNT_1) {
        ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        ti.sample_count = ddg_samples;
        ddg_ms = SDL_CreateGPUTexture(ddg_dev, &ti);
        if (!ddg_ms) {
            DDG_LOG("multisampled target %ux%u failed: %s\n", w, h, SDL_GetError());
            return 0;
        }
    }
    if (ddg_skip_depth) {
        ddg_depth = NULL;
    } else {
        ti.format = ddg_depth_fmt;
        ti.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        ti.sample_count = ddg_samples;
        ddg_depth = SDL_CreateGPUTexture(ddg_dev, &ti);
        if (!ddg_depth) {
            DDG_LOG("depth target %ux%u failed: %s\n", w, h, SDL_GetError());
            return 0;
        }
    }
    ddg_rts[ddg_cur_idx].va = va; ddg_rts[ddg_cur_idx].w = w;
    ddg_rts[ddg_cur_idx].h = h;
    ddg_rts[ddg_cur_idx].rt = ddg_rt; ddg_rts[ddg_cur_idx].depth = ddg_depth;
    ddg_rts[ddg_cur_idx].ms = ddg_ms;
    ddg_rts[ddg_cur_idx].draws = 1;
    ddg_rts[ddg_cur_idx].last_use = ddg_rt_tick;
    ddg_open_cur = &ddg_rts[ddg_cur_idx].open;
    ddg_rt_va = va;
    ddg_rt_w = w; ddg_rt_h = h;
    return 1;
}

/* ------------------------------------------------------------- vertex upload */

/* Map a vertex depth into [0,1].
 *
 * z arrives in the title's own depth range, not normalised: measured on the title
 * screen, perspective vertices carry z around 1,048,400 with SET_CLIP_MIN/MAX at
 * 0..16,777,215 (2^24-1, NV2A's 24-bit depth). Clamping that to [0,1] parked every
 * perspective vertex on the far plane, where it lost its depth test. Dividing by the
 * clip span puts the same vertex at 0.0625, which is where it belongs.
 *
 * Gated behind DAH_GPU_DEPTH_MAP, on by default now that clearing depth per frame
 * accompanies it. Mapping alone made the frame worse -- the dome disappeared -- because
 * the depth target was loaded rather than cleared after its first use, so stale depth
 * from earlier frames rejected geometry that should have passed. With a per-frame clear
 * the mapped and unmapped renders agree, so the mapping is doing its job without
 * changing the picture by accident. */
static float ddg_depth_norm(float z, const Nv2aBatch *b)
{
    float lo = 0.0f, hi = 1.0f;

    if (b->state && b->state->depth_max > b->state->depth_min && ddg_depth_map) {
        lo = b->state->depth_min;
        hi = b->state->depth_max;
    }
    z = (z - lo) / (hi - lo);
    return z < 0.0f ? 0.0f : (z > 1.0f ? 1.0f : z);
}

/* Whether a batch in pixels is part of the HUD, rather than a pass over the whole picture (a
 * fade, the glow) or work on some smaller surface: the bounds decide. */
static int ddg_sampled_target;          /* this batch's first texture was drawn here itself */
static float ddg_screen[3][4];          /* where this batch goes on the virtual screen */
static int ddg_on_screen;

static int ddg_part_of_picture(const Nv2aSurface *s, const float lo[2], const float hi[2])
{
    return !ddg_sampled_target && s->width >= 640 && s->height >= 480
        && (lo[0] > 1.0f || lo[1] > 1.0f
            || hi[0] < (float)s->width - 1.0f || hi[1] < (float)s->height - 1.0f);
}

static int ddg_cpu_belongs_on_screen(const Nv2aBatch *b, const Nv2aSurface *s)
{
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
    for (uint32_t i = 0; i < b->count; i++) {
        const Nv2aVertex *v = &b->vertices[i];
        lo[0] = fminf(lo[0], v->x); hi[0] = fmaxf(hi[0], v->x);
        lo[1] = fminf(lo[1], v->y); hi[1] = fmaxf(hi[1], v->y);
    }
    return ddg_part_of_picture(s, lo, hi);
}

static int ddg_vertices(SDL_GPUCommandBuffer *cmd, const Nv2aBatch *b,
                        const Nv2aSurface *s, const Nv2aTexture *tex)
{
    uint32_t n = b->count, i;
    size_t bytes = (size_t)n * DDG_VB_STRIDE;
    DdgVertex *d;
    float *f;

    if (bytes > ddg_stage_n * DDG_VB_STRIDE) {
        free(ddg_stage);
        ddg_stage_n = n + 256;
        ddg_stage = (DdgVertex *)malloc((size_t)ddg_stage_n * DDG_VB_STRIDE);
        if (!ddg_stage) { ddg_stage_n = 0; return 0; }
    }
    if (!DDG_GATHERS && bytes > ddg_ring[ddg_ring_i].vb_bytes) {
        /* Safe to release the old ones here: ddg_ring_slot already waited for the
         * submit that last used this slot, so nothing is reading them. Growing is
         * monotonic and stops once the biggest batch has been seen. */
        uint32_t nb = (uint32_t)bytes + 65536;
        if (ddg_ring[ddg_ring_i].vb)
            SDL_ReleaseGPUBuffer(ddg_dev, ddg_ring[ddg_ring_i].vb);
        if (ddg_ring[ddg_ring_i].vtb)
            SDL_ReleaseGPUTransferBuffer(ddg_dev, ddg_ring[ddg_ring_i].vtb);
        ddg_ring[ddg_ring_i].vb = SDL_CreateGPUBuffer(ddg_dev,
            &(SDL_GPUBufferCreateInfo){ .usage = SDL_GPU_BUFFERUSAGE_VERTEX,
                                        .size = nb, .props = 0 });
        ddg_ring[ddg_ring_i].vtb = SDL_CreateGPUTransferBuffer(ddg_dev,
            &(SDL_GPUTransferBufferCreateInfo){ .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                                               .size = nb, .props = 0 });
        if (!ddg_ring[ddg_ring_i].vb || !ddg_ring[ddg_ring_i].vtb) {
            DDG_LOG("vertex buffer alloc failed\n");
            ddg_ring[ddg_ring_i].vb_bytes = 0;
            return 0;
        }
        ddg_ring[ddg_ring_i].vb_bytes = nb;
        ddg_ring[ddg_ring_i].vtb_bytes = nb;
    }

    ddg_on_screen = dah_vr_stereo() && ddg_cpu_belongs_on_screen(b, s)
                    && dah_vr_screen((int)ddg_eye, ddg_screen);
    d = ddg_stage;
    /* Point-coverage probe: which batches actually draw at the chosen pixel? */
    if (ddg_probe_on && ddg_probe_hits < 60) {
        uint32_t k;
        for (k = 0; k + 2 < n; k += 3) {
            const Nv2aVertex *p0 = &b->vertices[k];
            const Nv2aVertex *p1 = &b->vertices[k + 1];
            const Nv2aVertex *p2 = &b->vertices[k + 2];
            float bx0 = p0->x, bx1 = p0->x, by0 = p0->y, by1 = p0->y;
            float d1, d2, d3;
            if (p1->x < bx0) bx0 = p1->x;
            if (p2->x < bx0) bx0 = p2->x;
            if (p1->x > bx1) bx1 = p1->x;
            if (p2->x > bx1) bx1 = p2->x;
            if (p1->y < by0) by0 = p1->y;
            if (p2->y < by0) by0 = p2->y;
            if (p1->y > by1) by1 = p1->y;
            if (p2->y > by1) by1 = p2->y;
            if (!(ddg_probe_x >= bx0 && ddg_probe_x <= bx1 &&
                  ddg_probe_y >= by0 && ddg_probe_y <= by1))
                continue;
            /* Full-screen passes (composite, post-effects) cover every pixel and
             * would fill the log before any real geometry is seen. Skip anything
             * spanning most of the surface. */
            if ((bx1 - bx0) > 0.7f * (float)s->width &&
                (by1 - by0) > 0.7f * (float)s->height)
                continue;
            d1 = (p1->x - p0->x) * (ddg_probe_y - p0->y) -
                 (p1->y - p0->y) * (ddg_probe_x - p0->x);
            d2 = (p2->x - p1->x) * (ddg_probe_y - p1->y) -
                 (p2->y - p1->y) * (ddg_probe_x - p1->x);
            d3 = (p0->x - p2->x) * (ddg_probe_y - p2->y) -
                 (p0->y - p2->y) * (ddg_probe_x - p2->x);
            if (!((d1 >= 0 && d2 >= 0 && d3 >= 0) || (d1 <= 0 && d2 <= 0 && d3 <= 0)))
                continue;
            ddg_probe_hits++;
            DDG_LOG("probe hit (%.0f,%.0f) tri#%u v=(%.1f,%.1f)(%.1f,%.1f)(%.1f,%.1f) "
                    "uv=(%.3f,%.3f)(%.3f,%.3f)(%.3f,%.3f) t0=%08X %ux%u t1=%s t2=%s t3=%s rc=%d\n"
                    "      seq=%u blend_en=%u src=0x%X dst=0x%X eq=0x%X\n",
                    ddg_probe_x, ddg_probe_y, k / 3,
                    p0->x, p0->y, p1->x, p1->y, p2->x, p2->y,
                    p0->u, p0->v, p1->u, p1->v, p2->u, p2->v,
                    b->texture ? b->texture->offset : 0u,
                    b->texture ? b->texture->width : 0u,
                    b->texture ? b->texture->height : 0u,
                    b->texture1 ? "yes" : "no", b->texture2 ? "yes" : "no",
                    b->texture3 ? "yes" : "no",
                    b->rc ? (int)((b->rc->control >> 16) & 0xF) : -1,
                    (unsigned)ddg_n_draws,
                    b->state ? b->state->blend_enable : 0u,
                    b->state ? b->state->blend_src : 0u,
                    b->state ? b->state->blend_dst : 0u,
                    b->state ? b->state->blend_eq : 0u);
            break;
        }
    }
    /* Highest rhw in the batch: 1.0 throughout means pre-transformed (HUD, text),
     * anything below means the title produced perspective vertices and w has to be
     * divided back out. Computed once, before the loop, so it cannot drift with i. */
    {
        uint32_t k;
        ddg_batch_rhw = 0.0f;
        for (k = 0; k < n; k++)
            if (b->vertices[k].rhw > ddg_batch_rhw)
                ddg_batch_rhw = b->vertices[k].rhw;
    }
    if (ddg_vert_log && ddg_vert_log_n < 500 &&
        (ddg_batch_rhw < 0.999f ||
         (ddg_vert_log > 1 && (ddg_n_draws % 900u) == 0u) ||
         ddg_new_surface(s->color_va))) {
        float xmin = 1e30f, xmax = -1e30f, ymin = 1e30f, ymax = -1e30f;
        float zmin = 1e30f, zmax = -1e30f;
        float rmin = 1e30f, rmax = -1e30f;
        float m1 = 1e30f, M1 = -1e30f, m2 = 1e30f, M2 = -1e30f, p1, p2;
        uint32_t j, nan = 0, off = 0;
        for (j = 0; j < n; j++) {
            const Nv2aVertex *w2 = &b->vertices[j];
            if (!(w2->x == w2->x) || !(w2->y == w2->y) || !(w2->z == w2->z)) {
                nan++;
                continue;
            }
            if (w2->x < xmin) xmin = w2->x;
            if (w2->x > xmax) xmax = w2->x;
            if (w2->y < ymin) ymin = w2->y;
            if (w2->y > ymax) ymax = w2->y;
            if (w2->z < zmin) zmin = w2->z;
            if (w2->z > zmax) zmax = w2->z;
            if (w2->rhw < rmin) rmin = w2->rhw;
            if (w2->rhw > rmax) rmax = w2->rhw;
            /* Candidate transforms, per vertex, so the pairing is right. If
             * x is clip-space and rhw is 1/w then x*rhw is NDC and should sit
             * in -1..1; if rhw is actually w then x/rhw is the one that fits.
             * Measuring both settles the toolkit's contradiction without
             * guessing. */
            if (!(w2->x == w2->x) || !(w2->rhw == w2->rhw))
                continue;
            p1 = w2->x * w2->rhw;
            p2 = w2->rhw != 0.0f ? w2->x / w2->rhw : 0.0f;
            if (p1 < m1) m1 = p1;
            if (p1 > M1) M1 = p1;
            if (p2 < m2) m2 = p2;
            if (p2 > M2) M2 = p2;
            if (w2->x < 0.0f || w2->x > (float)s->width ||
                w2->y < 0.0f || w2->y > (float)s->height)
                off++;
        }
        DDG_LOG("verts n=%u surf=%ux%u x=%.1f..%.1f y=%.1f..%.1f z=%.4f..%.4f "
                "rhw=%.7g..%.7g nan=%u off-surface=%u\n"
                "      x*rhw=%.3f..%.3f  x/rhw=%.1f..%.1f\n"
                "      clip z=%.4f..%.4f  z/clipspan=%.6f..%.6f\n"
                "      depth_func=0x%03X write=%u test=%u zeta=0x%08X surf_va=0x%08X\n",
                n, s->width, s->height, xmin, xmax, ymin, ymax, zmin, zmax,
                rmin, rmax, nan, off, m1, M1, m2, M2,
                b->state ? b->state->depth_min : -1.0f,
                b->state ? b->state->depth_max : -1.0f,
                b->state && b->state->depth_max > b->state->depth_min
                    ? (zmin - b->state->depth_min) /
                      (b->state->depth_max - b->state->depth_min)
                    : -1.0f,
                b->state && b->state->depth_max > b->state->depth_min
                    ? (zmax - b->state->depth_min) /
                      (b->state->depth_max - b->state->depth_min)
                    : -1.0f,
                b->state ? b->state->depth_func : 0,
                b->state ? b->state->depth_write : 0,
                b->state ? b->state->depth_test_enable : 0,
                b->state ? b->state->zeta_va : 0u,
                s->color_va);
        ddg_vert_log_n++;
    }

    for (i = 0; i < n; i++) {
        const Nv2aVertex *v = &b->vertices[i];
        uint32_t c = v->diffuse;
        f = (float *)d;
        /* Bounds over the raw window-space positions, for the isolated batch set.
         * Vertices arrive already in surface pixels with z in 0..1, so "did this
         * batch land on screen" is answerable directly from these -- no GPU
         * readback needed, and unlike the rasteriser's own counters this is
         * observing the data the GPU path actually receives. */
        /* Surface pixels -> Vulkan NDC. NV2A window coordinates have y growing
         * downward from the top row, and so does a Vulkan framebuffer, so this
         * LOOKS like it needs no flip -- but the picture came out upside down,
         * which means the surface rows reach us bottom-up. Flipping here, and
         * only here, is what makes the GPU path agree with the CPU rasteriser
         * on the same vertex data. */
        f[0] = (v->x / (float)s->width) * 2.0f - 1.0f;
        f[1] = 1.0f - (v->y / (float)s->height) * 2.0f;
        f[2] = ddg_depth_norm(v->z, b);
        f[3] = 1.0f;
        /* Perspective-correct interpolation: hand the GPU clip coordinates
         * (ndc * w, w) instead of w = 1, which interpolated every attribute
         * linearly in screen space and warped textures across big polygons
         * (docs/gpu-audit.md finding 9). Pre-transformed batches have rhw 1. */
        if (ddg_persp && v->rhw > 0.0f && v->rhw < 1e30f) {
            float w = 1.0f / v->rhw;
            f[0] *= w; f[1] *= w; f[2] *= w; f[3] = w;
        }
        if (ddg_on_screen) {            /* as in ddg_prog_tail */
            float (*vr)[4] = ddg_screen;
            const float w = f[3], x = f[0] / w, y = f[1] / w, z = f[2] / w;
            const float vw = vr[2][0] * x + vr[2][1] * y + vr[2][2];
            f[0] = (vr[0][0] * x + vr[0][1] * y + vr[0][2]) * w;
            f[1] = (vr[1][0] * x + vr[1][1] * y + vr[1][2]) * w;
            f[2] = z * vw * w;
            f[3] = vw * w;
        }
        memcpy(&f[18], v->tc, sizeof v->tc);
        f[4] = ((c >> 16) & 0xFFu) / 255.0f;
        f[5] = ((c >> 8) & 0xFFu) / 255.0f;
        f[6] = (c & 0xFFu) / 255.0f;
        f[7] = ((c >> 24) & 0xFFu) / 255.0f;
        /* Texels -> 0..1, which is what the sampler wants. */
        f[8] = tex && tex->width  ? v->u / (float)tex->width  : 0.0f;
        f[9] = tex && tex->height ? v->v / (float)tex->height : 0.0f;
        /* v1 and fog. The combiner's default final sum is v1 + r0, so a program
         * that reads v1 and is handed zero loses its specular term outright. */
        c = v->specular;
        f[10] = ((c >> 16) & 0xFFu) / 255.0f;
        f[11] = ((c >> 8) & 0xFFu) / 255.0f;
        f[12] = (c & 0xFFu) / 255.0f;
        f[13] = ((c >> 24) & 0xFFu) / 255.0f;
        c = v->fog;
        f[14] = ((c >> 16) & 0xFFu) / 255.0f;
        f[15] = ((c >> 8) & 0xFFu) / 255.0f;
        f[16] = (c & 0xFFu) / 255.0f;
        f[17] = ((c >> 24) & 0xFFu) / 255.0f;
        if (ddg_fog_dbg == 1)
            f[17] = 1.0f;               /* diagnostic: no fog anywhere */
        else if (ddg_fog_dbg == 2)
            f[17] = 1.0f - f[17];       /* diagnostic: factor inverted */
        d++;
    }
    ddg_n_verts += n;

    if (DDG_GATHERS)
        return gather_put(ddg_dev, 0, ddg_stage, bytes, &ddg_put_v);
    if (ddg_skip_vb)
        return 1;               /* buffers exist and get bound; nothing copied */
    {
        void *map = SDL_MapGPUTransferBuffer(ddg_dev, ddg_ring[ddg_ring_i].vtb, true);
        if (!map) return 0;
        memcpy(map, ddg_stage, bytes);
        SDL_UnmapGPUTransferBuffer(ddg_dev, ddg_ring[ddg_ring_i].vtb);
    }
    {
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_UploadToGPUBuffer(
            cp,
            &(SDL_GPUTransferBufferLocation){ .transfer_buffer = ddg_ring[ddg_ring_i].vtb,
                                             .offset = 0 },
            &(SDL_GPUBufferRegion){ .buffer = ddg_ring[ddg_ring_i].vb, .offset = 0,
                                    .size = (Uint32)bytes },
            true);
        SDL_EndGPUCopyPass(cp);
    }
    return 1;
}


/* ------------------------------------------------- vertex programs on the GPU
 *
 * On by default (DAH_GPU_VSH=0: off): the executor hands over vertex-program batches untransformed
 * (Nv2aProgramBatch) and the program runs here, translated to GLSL by the
 * toolkit's nv2a_vsh_glsl.c (checked against the interpreter by
 * tools/vsh_gpu_check.c). The shader's epilogue repeats, per vertex, what the
 * CPU route does after the program: transform_vertex's w fix-up and AA scale,
 * raster_xf_clipped's two clip planes (as clip distances, in the same clip
 * space), backend_from_xf's colour packing, fog factor and texcoord scales,
 * and ddg_vertices' pixels -> NDC, depth mapping and ndc * w. It writes the
 * varyings the fragment shaders already read. */
static volatile int ddg_vsh_on = -1;

/* 9 or F10 in the window: flip vertex programs between the GPU and the CPU route
 * live, for A/B comparisons in the same spot. Read by the executor thread at
 * every program batch; a refused batch takes the CPU route unchanged. */
void dah_gpu_draw_vsh_toggle(void)
{
    ddg_vsh_on = ddg_vsh_on > 0 ? 0 : 1;
    fprintf(stderr, "[GPU] F10: vertex programs now on the %s (key 9 / F10)\n", ddg_vsh_on ? "GPU" : "CPU");
}
static unsigned long long ddg_n_prog, ddg_n_prog_refused;

typedef struct {
    float c[192][4];
    float aa[4];      /* aa_sx, aa_sy, clip_w, clip_z */
    float surf[4];    /* W, H, depth lo, depth hi */
    float uv[4];      /* uv_scale.xy, texture width, height (0: no texture) */
    float fog[4];     /* enable, mode, param0, param1 */
    float fogc[4];    /* rgb, debug mode */
    float tcs[2][4];  /* stage scales: s0.xy s1.xy | s2.xy s3.xy */
    float misc[4];    /* near-z plane on */
    float vr[3][4];   /* rows of dah_vr_screen_rows; vr[0][3]: use them */
} DdgProgUniforms;

static const char *ddg_prog_head =
    "#version 450\n"
    "layout(location = 0) in vec4 aV[16];\n"
    "layout(location = 0) out vec4 vCol;\n"
    "layout(location = 1) out vec2 vUV;\n"
    "layout(location = 2) out vec4 vSpec;\n"
    "layout(location = 3) out vec4 vFog;\n"
    "layout(location = 4) out vec4 vT0;\n"
    "layout(location = 5) out vec4 vT1;\n"
    "layout(location = 6) out vec4 vT2;\n"
    "layout(location = 7) out vec4 vT3;\n"
    "out float gl_ClipDistance[2];\n"
    "layout(std140, set = 1, binding = 0) uniform U {\n"
    "    vec4 c[192]; vec4 u_aa; vec4 u_surf; vec4 u_uv; vec4 u_fog; vec4 u_fogc;\n"
    "    vec4 u_tcs[2]; vec4 u_misc; vec4 u_vr[3];\n"
    "};\n"
    "#define NV2A_C(i) c[i]\n";

static const char *ddg_prog_tail =
    "float ddg_fogf(float d) {\n"
    "    if (u_fog.x == 0.0) return 1.0;\n"
    "    int mode = int(u_fog.y);\n"
    "    float px = u_fog.z, py = u_fog.w, f;\n"
    "    if (isinf(d)) return (mode == 0x801 || mode == 0x802 || mode == 0x803) ? 0.0 : 1.0;\n"
    "    if (mode == 0x800 || mode == 0x802) f = px + exp2(d * py * 16.0) - 1.5;\n"
    "    else if (mode == 0x801 || mode == 0x803) f = px + exp2(-d * d * py * py * 32.0) - 1.5;\n"
    "    else f = px + d * py - 1.0;\n"
    "    if (mode == 0x802 || mode == 0x803 || mode == 0x804) f = abs(f);\n"
    "    if (isnan(f)) f = 1.0;\n"
    "    return clamp(f, 0.0, 1.0);\n"
    "}\n"
    "vec4 ddg_q8(vec4 c) { return floor(clamp(c, 0.0, 1.0) * 255.0 + 0.5) / 255.0; }\n"
    "void main() {\n"
    "    vec4 p, d0, d1, fg, t0, t1, t2, t3;\n"
    "    nv2a_vsh(aV, p, d0, d1, fg, t0, t1, t2, t3);\n"
    "    precise float w = p.w;\n"
    /* transform_vertex: +0 and +inf draw at w = 1; -0 and -inf stay and clip */
    "    if ((w == 0.0 || isinf(w)) && (floatBitsToUint(w) >> 31) == 0u) w = 1.0;\n"
    "    precise float x = p.x * u_aa.x;\n"
    "    precise float y = p.y * u_aa.y;\n"
    /* raster_xf_clipped: w >= NV_CLIP_W, z*w - clip_z*w >= 0 */
    "    precise float zw = p.z * w;\n"
    "    gl_ClipDistance[0] = w - u_aa.z;\n"
    "    gl_ClipDistance[1] = u_misc.x != 0.0 ? zw - u_aa.w * w : 1.0;\n"
    /* ddg_vertices */
    "    float nx = (x / u_surf.x) * 2.0 - 1.0;\n"
    "    float ny = 1.0 - (y / u_surf.y) * 2.0;\n"
    "    float nz = clamp((p.z - u_surf.z) / (u_surf.w - u_surf.z), 0.0, 1.0);\n"
    "    if (u_vr[0].w != 0.0) {\n"           /* on the virtual screen (dah_vr_view.h) */
    "        vec3 q = vec3(nx, ny, 1.0);\n"
    "        float vw = dot(u_vr[2].xyz, q);\n"
    "        gl_Position = vec4(dot(u_vr[0].xyz, q), dot(u_vr[1].xyz, q), nz * vw, vw) * w;\n"
    "    } else\n"
    "    gl_Position = vec4(nx * w, ny * w, nz * w, w);\n"
    /* backend_from_xf + ddg_vertices' unpacking */
    "    vCol = ddg_q8(d0);\n"
    "    vSpec = ddg_q8(d1);\n"
    "    float fa = floor(ddg_fogf(fg.x) * 255.0 + 0.5) / 255.0;\n"
    "    if (u_fogc.w == 1.0) fa = 1.0; else if (u_fogc.w == 2.0) fa = 1.0 - fa;\n"
    "    vFog = vec4(u_fogc.rgb, fa);\n"
    "    vUV = vec2(u_uv.z > 0.0 ? (t0.x * u_uv.x) / u_uv.z : 0.0,\n"
    "               u_uv.w > 0.0 ? (t0.y * u_uv.y) / u_uv.w : 0.0);\n"
    "    vT0 = vec4(t0.xy * u_tcs[0].xy, t0.zw);\n"
    "    vT1 = vec4(t1.xy * u_tcs[0].zw, t1.zw);\n"
    "    vT2 = vec4(t2.xy * u_tcs[1].xy, t2.zw);\n"
    "    vT3 = vec4(t3.xy * u_tcs[1].zw, t3.zw);\n"
    "}\n";

#define DDG_VSH_SLOTS 1024            /* open-addressed by program hash */
static struct { uint64_t hash; SDL_GPUShader *vs; int failed, placed; } ddg_vsh[DDG_VSH_SLOTS];
static int ddg_vsh_n;
static int ddg_prog_placed;             /* the program places its vertices with constants 36 to 39 */

/* The vertex shader for a program, compiled on first sight. NULL: this program
 * cannot be run here (translation or compile failed, or the table is full);
 * its batches stay on the CPU. */
static SDL_GPUShader *ddg_prog_shader(const Nv2aProgramBatch *pb)
{
    static char body[1 << 18], src[(1 << 18) + 8192];
    uint32_t k = (uint32_t)(pb->program_hash % DDG_VSH_SLOTS);
    int len;

    for (;; k = (k + 1) % DDG_VSH_SLOTS) {
        if (ddg_vsh[k].hash == pb->program_hash)
        {
            ddg_prog_placed = ddg_vsh[k].placed;
            return ddg_vsh[k].failed ? NULL : ddg_vsh[k].vs;
        }
        if (!ddg_vsh[k].hash)
            break;
    }
    if (ddg_vsh_n >= DDG_VSH_SLOTS * 3 / 4)
        return NULL;
    ddg_vsh_n++;
    ddg_vsh[k].hash = pb->program_hash;
    ddg_vsh[k].failed = 1;
    len = nv2a_vsh_glsl(pb->program, pb->program_start, body, sizeof body);
    if (len <= 0) {
        DDG_LOG("vsh: program %016llx did not translate (%d)\n",
                (unsigned long long)pb->program_hash, len);
        return NULL;
    }
    ddg_prog_placed = ddg_vsh[k].placed = strstr(body, "NV2A_C(39)") != NULL;
    snprintf(src, sizeof src, "%s%s%s", ddg_prog_head, body, ddg_prog_tail);
    {   /* Debug only: DAH_GPU_VSH_DUMP=<dir> saves each translated program's body. */
        const char *dd = getenv("DAH_GPU_VSH_DUMP");
        if (dd && *dd) {
            char path[512];
            FILE *f;
            snprintf(path, sizeof path, "%s/%016llx.glsl", dd,
                     (unsigned long long)pb->program_hash);
            if ((f = fopen(path, "w"))) { fputs(body, f); fclose(f); }
        }
    }
    if ((ddg_vsh[k].vs = warm_shader(SDL_GPU_SHADERSTAGE_VERTEX, src, 0, 1)) != NULL)
        ddg_vsh[k].failed = 0;
    DDG_LOG("vsh: program %016llx %s (%d programs)\n",
            (unsigned long long)pb->program_hash,
            ddg_vsh[k].failed ? "FAILED to compile" : "compiled", ddg_vsh_n);
    return ddg_vsh[k].failed ? NULL : ddg_vsh[k].vs;
}

/* Grow a ring slot's GPU buffer and its staging buffer to hold `bytes`. Safe
 * for the same reason as in ddg_vertices: the slot's last submit has finished. */
static int ddg_grow(SDL_GPUBuffer **buf, SDL_GPUTransferBuffer **tb, uint32_t *have,
                    size_t bytes, SDL_GPUBufferUsageFlags usage)
{
    uint32_t nb;

    if (bytes <= *have)
        return 1;
    nb = (uint32_t)bytes + 65536;
    if (*buf) SDL_ReleaseGPUBuffer(ddg_dev, *buf);
    if (*tb) SDL_ReleaseGPUTransferBuffer(ddg_dev, *tb);
    *buf = SDL_CreateGPUBuffer(ddg_dev, &(SDL_GPUBufferCreateInfo){
        .usage = usage, .size = nb, .props = 0 });
    *tb = SDL_CreateGPUTransferBuffer(ddg_dev, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = nb, .props = 0 });
    if (!*buf || !*tb) {
        DDG_LOG("program batch buffer alloc failed (%u bytes)\n", nb);
        *have = 0;
        return 0;
    }
    *have = nb;
    return 1;
}

static int ddg_upload(SDL_GPUCommandBuffer *cmd, SDL_GPUTransferBuffer *tb,
                      SDL_GPUBuffer *buf, const void *data, size_t bytes)
{
    void *map = SDL_MapGPUTransferBuffer(ddg_dev, tb, true);
    SDL_GPUCopyPass *cp;

    if (!map)
        return 0;
    memcpy(map, data, bytes);
    SDL_UnmapGPUTransferBuffer(ddg_dev, tb);
    cp = SDL_BeginGPUCopyPass(cmd);
    SDL_UploadToGPUBuffer(cp,
        &(SDL_GPUTransferBufferLocation){ .transfer_buffer = tb, .offset = 0 },
        &(SDL_GPUBufferRegion){ .buffer = buf, .offset = 0, .size = (Uint32)bytes },
        true);
    SDL_EndGPUCopyPass(cp);
    return 1;
}

/* The same for a program batch that the main camera did not draw. */
static int ddg_belongs_on_screen(const Nv2aProgramBatch *pb, const Nv2aSurface *s)
{
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };

    if (ddg_prog_placed)            /* an interface window: its own camera, on the picture */
        return !ddg_sampled_target && s->width >= 640 && s->height >= 480;
    for (uint32_t i = 0; i < pb->input_count; i++) {        /* already in pixels */
        const float *v = pb->inputs[i][0];
        lo[0] = fminf(lo[0], v[0]); hi[0] = fmaxf(hi[0], v[0]);
        lo[1] = fminf(lo[1], v[1]); hi[1] = fmaxf(hi[1], v[1]);
    }
    return ddg_part_of_picture(s, lo, hi);
}

/* ddg_vertices' counterpart for a program batch: inputs into the slot's vertex
 * buffer, indices into its index buffer, constants and epilogue parameters
 * into the vertex uniform block. */
static int ddg_prog_upload(SDL_GPUCommandBuffer *cmd, const Nv2aProgramBatch *pb,
                           const Nv2aSurface *s, const Nv2aTexture *tex)
{
    static DdgProgUniforms u;
    size_t vbytes = (size_t)pb->input_count * sizeof pb->inputs[0];
    size_t ibytes = (size_t)pb->index_count * sizeof pb->indices[0];
    const Nv2aRenderState *rs = pb->base.state;
    int st;

    if (DDG_GATHERS) {
        /* The right eye draws the very vertices the left one just put there. */
        static unsigned long put_number, put_batch;
        if (!(ddg_eye && put_batch == ddg_batch_id && put_number == gather_number())
            && !(gather_reserve(ddg_dev, vbytes, ibytes)
                 && gather_put(ddg_dev, 0, pb->inputs, vbytes, &ddg_put_v)
                 && gather_put(ddg_dev, 1, pb->indices, ibytes, &ddg_put_i)))
            return 0;
        put_number = gather_number();
        put_batch = ddg_batch_id;
        goto constants;
    }
    if (!ddg_grow(&ddg_ring[ddg_ring_i].vb, &ddg_ring[ddg_ring_i].vtb,
                  &ddg_ring[ddg_ring_i].vb_bytes, vbytes, SDL_GPU_BUFFERUSAGE_VERTEX))
        return 0;
    ddg_ring[ddg_ring_i].vtb_bytes = ddg_ring[ddg_ring_i].vb_bytes;
    if (!ddg_grow(&ddg_pring[ddg_ring_i].ib, &ddg_pring[ddg_ring_i].itb,
                  &ddg_pring[ddg_ring_i].bytes, ibytes, SDL_GPU_BUFFERUSAGE_INDEX))
        return 0;
    if (!ddg_upload(cmd, ddg_ring[ddg_ring_i].vtb, ddg_ring[ddg_ring_i].vb,
                    pb->inputs, vbytes) ||
        !ddg_upload(cmd, ddg_pring[ddg_ring_i].itb, ddg_pring[ddg_ring_i].ib,
                    pb->indices, ibytes))
        return 0;
constants:
    memcpy(u.c, pb->constants, sizeof u.c);
    memset(u.vr, 0, sizeof u.vr);
    ddg_on_screen = dah_vr_armed()
                    && !(ddg_prog_placed && dah_vr_place_batch(u.c + 36, (int)ddg_eye))
                    && ddg_belongs_on_screen(pb, s) && dah_vr_screen((int)ddg_eye, ddg_screen);
    if (ddg_on_screen) {
        memcpy(u.vr, ddg_screen, sizeof u.vr);
        u.vr[0][3] = 1.0f;
    }
    u.aa[0] = pb->aa_sx; u.aa[1] = pb->aa_sy;
    u.aa[2] = pb->clip_w; u.aa[3] = pb->clip_z;
    u.surf[0] = (float)s->width; u.surf[1] = (float)s->height;
    u.surf[2] = 0.0f; u.surf[3] = 1.0f;                     /* ddg_depth_norm */
    if (rs && rs->depth_max > rs->depth_min && ddg_depth_map) {
        u.surf[2] = rs->depth_min;
        u.surf[3] = rs->depth_max;
    }
    u.uv[0] = pb->uv_scale[0]; u.uv[1] = pb->uv_scale[1];
    u.uv[2] = tex ? (float)tex->width : 0.0f;
    u.uv[3] = tex ? (float)tex->height : 0.0f;
    u.fog[0] = pb->fog_enable ? 1.0f : 0.0f;
    u.fog[1] = (float)pb->fog_mode;
    u.fog[2] = pb->fog_param[0]; u.fog[3] = pb->fog_param[1];
    u.fogc[0] = pb->fog_rgb[0]; u.fogc[1] = pb->fog_rgb[1]; u.fogc[2] = pb->fog_rgb[2];
    u.fogc[3] = (float)ddg_fog_dbg;
    for (st = 0; st < 4; st++) {
        u.tcs[st / 2][(st & 1) * 2 + 0] = pb->tc_scale[st][0];
        u.tcs[st / 2][(st & 1) * 2 + 1] = pb->tc_scale[st][1];
    }
    u.misc[0] = pb->clip_near_z ? 1.0f : 0.0f;
    if (!DDG_GATHERS)
        SDL_PushGPUVertexUniformData(cmd, 0, &u, sizeof u);
    ddg_push = &u;
    ddg_push_size = sizeof u;
    ddg_n_verts += pb->index_count;
    return 1;
}

/* Debug only: DAH_GPU_INPUT_LOG=<file> records each distinct vertex-program
 * batch (by its first vertex's inputs) once: program hash, counts, the texture
 * stages (format, size, levels, first bytes), all 192 vertex program constant registers, and
 * the first vertices' sixteen inputs as the executor fetched them. With
 * DAH_GPU_INPUT_ALL set it logs every batch instead, in draw order, in a short form
 * (frame, registers 28-39, first vertex position). With DAH_GPU_INPUT_FRAMES=<f> or
 * <a>-<b> (comma separated) it also logs every batch drawn on those flips, dedupe off,
 * in the full form - the only way to see a batch at a frame of your choosing, since a
 * batch is otherwise recorded at its first draw and nowhere else. The ground truth for
 * the disc's vertex and texture formats (docs/formats/assets.md): a decoded buffer is
 * right when its vertices reproduce these inputs. */
extern unsigned long dah_gpu_flips;      /* dah_gpu_sdl3.c */
static FILE *ddg_input_log;
static int ddg_input_log_state;          /* 0 unknown, 1 on, 2 off */
static int ddg_input_all;                /* DAH_GPU_INPUT_ALL: every batch, short form */
#define DDG_INPUT_SEEN 65536u
static uint64_t ddg_input_seen[DDG_INPUT_SEEN];
/* DAH_GPU_INPUT_FRAMES=<f>[,<f>|<a>-<b>]...: log every batch drawn on those flips,
 * dedupe off. The dedupe records a batch once, at its first draw, so without this the
 * frame a batch is captured at is whatever the first draw happened to be - and a bone
 * palette is only interpretable at a frame whose animation phase is known. */
#define DDG_INPUT_FRAMES 64
static unsigned long ddg_input_f0[DDG_INPUT_FRAMES], ddg_input_f1[DDG_INPUT_FRAMES];
static int ddg_input_nframes;

static int ddg_input_frame_wanted(unsigned long f)
{
    int i;
    for (i = 0; i < ddg_input_nframes; i++)
        if (f >= ddg_input_f0[i] && f <= ddg_input_f1[i])
            return 1;
    return 0;
}

static void ddg_input_frames_parse(const char *spec)
{
    while (*spec && ddg_input_nframes < DDG_INPUT_FRAMES) {
        char *end;
        unsigned long a = strtoul(spec, &end, 10);
        if (end == spec)
            break;
        spec = end;
        if (*spec == '-') {
            unsigned long b;
            spec++;
            b = strtoul(spec, &end, 10);
            if (end == spec)
                break;
            spec = end;
            ddg_input_f0[ddg_input_nframes] = a;
            ddg_input_f1[ddg_input_nframes] = b;
        } else {
            ddg_input_f0[ddg_input_nframes] = a;
            ddg_input_f1[ddg_input_nframes] = a;
        }
        ddg_input_nframes++;
        if (*spec == ',')
            spec++;
    }
}


static void ddg_input_tex(const char *tag, const Nv2aTexture *t)
{
    const uint8_t *p;
    unsigned k;
    if (!t || !t->offset)
        return;
    p = (const uint8_t *)GUEST_PTR(t->offset);
    fprintf(ddg_input_log, "T %s fmt=0x%02X %ux%u levels=%u pitch=%u first=", tag,
            t->color, t->width, t->height, t->levels, t->pitch);
    for (k = 0; k < 32; k++)
        fprintf(ddg_input_log, "%02x", p[k]);
    fputc('\n', ddg_input_log);
}

static void ddg_input_record(const Nv2aProgramBatch *pb)
{
    uint64_t h = 1469598103934665603ull;
    const uint8_t *v0 = (const uint8_t *)pb->inputs[0];
    uint32_t i, k, slot, nv;

    if (!ddg_input_log_state) {
        const char *f = getenv("DAH_GPU_INPUT_LOG");
        ddg_input_log_state = 2;
        if (f && f[0] && (ddg_input_log = fopen(f, "w")))
            ddg_input_log_state = 1;
        ddg_input_all = getenv("DAH_GPU_INPUT_ALL") != NULL;
        {
            const char *fr = getenv("DAH_GPU_INPUT_FRAMES");
            if (fr && fr[0])
                ddg_input_frames_parse(fr);
        }
    }
    if (ddg_input_log_state != 1)
        return;
    if (ddg_input_all) {
        if (ddg_input_nframes && !ddg_input_frame_wanted(dah_gpu_flips))
            return;
        /* every batch, in draw order: frame, registers 28-39, first vertex position.
         * With DAH_GPU_INPUT_FRAMES also set this is restricted to those flips - a
         * full run at every flip is ~90 MB and buries the batches worth reading. */
        fprintf(ddg_input_log, "A %lu %016llx", dah_gpu_flips, (unsigned long long)pb->program_hash);
        for (i = 28; pb->constants && i < 40; i++)
            fprintf(ddg_input_log, " %.9g,%.9g,%.9g,%.9g", pb->constants[i][0], pb->constants[i][1],
                    pb->constants[i][2], pb->constants[i][3]);
        fprintf(ddg_input_log, " v %a,%a,%a\n", pb->inputs[0][0][0], pb->inputs[0][0][1], pb->inputs[0][0][2]);
        return;
    }
    if (!ddg_input_frame_wanted(dah_gpu_flips)) {
        /* Not a frame we asked for: record the batch only the first time it appears. */
        for (i = 0; i < sizeof(float) * 16 * 4; i++)
            h = (h ^ v0[i]) * 1099511628211ull;
        h |= 1;
        for (slot = (uint32_t)h & (DDG_INPUT_SEEN - 1);;
             slot = (slot + 1) & (DDG_INPUT_SEEN - 1)) {
            if (ddg_input_seen[slot] == h)
                return;
            if (!ddg_input_seen[slot])
                break;
        }
        ddg_input_seen[slot] = h;
    }
    fprintf(ddg_input_log, "B prog=%016llx inputs=%u indices=%u frame=%lu\n",
            (unsigned long long)pb->program_hash, pb->input_count, pb->index_count, dah_gpu_flips);
    ddg_input_tex("0", pb->base.texture);
    ddg_input_tex("1", pb->base.texture1);
    ddg_input_tex("2", pb->base.texture2);
    ddg_input_tex("3", pb->base.texture3);
    if (pb->constants) {
        fprintf(ddg_input_log, "C");
        for (i = 0; i < 192; i++)
            fprintf(ddg_input_log, " %.9g,%.9g,%.9g,%.9g", pb->constants[i][0], pb->constants[i][1],
                    pb->constants[i][2], pb->constants[i][3]);
        fputc('\n', ddg_input_log);
    }
    nv = pb->input_count < 4 ? pb->input_count : 4;
    for (i = 0; i < nv; i++) {
        fprintf(ddg_input_log, "V %u", i);
        for (k = 0; k < 16; k++)
            fprintf(ddg_input_log, " %a,%a,%a,%a", pb->inputs[i][k][0], pb->inputs[i][k][1],
                    pb->inputs[i][k][2], pb->inputs[i][k][3]);
        fputc('\n', ddg_input_log);
    }
}

int dah_gpu_draw_program(const Nv2aSurface *s, const Nv2aProgramBatch *pb)
{
    SDL_GPUShader *vs;

    if (ddg_input_log_state != 2 && pb->input_count)
        ddg_input_record(pb);

    if (ddg_vsh_on < 0) {
        const char *e = getenv("DAH_GPU_VSH");
        ddg_vsh_on = !(e && e[0] == '0');      /* default on since 12-05 */
        DDG_LOG("vertex programs on the %s (DAH_GPU_VSH)\n", ddg_vsh_on ? "GPU" : "CPU");
    }
    if (!ddg_vsh_on || !ddg_active || ddg_failed || !pb->index_count || !pb->input_count)
        return 0;
    if (!(vs = ddg_prog_shader(pb))) {
        ddg_n_prog_refused++;
        return 0;
    }
    ddg_prog = pb;
    ddg_prog_vs = vs;
    ddg_prog_refused = 0;
    dah_gpu_draw(s, &pb->base);
    ddg_prog = NULL;
    ddg_prog_vs = NULL;
    if (ddg_prog_refused) {
        ddg_n_prog_refused++;
        return 0;
    }
    if ((++ddg_n_prog & ((1ull << 20) - 1)) == 0)
        DDG_LOG("vsh: %llu program batches on the GPU, %llu refused, %d programs\n",
                ddg_n_prog, ddg_n_prog_refused, ddg_vsh_n);
    return 1;
}

/* ------------------------------------------------------------------ textures */

/* Bytes per texel in guest memory, per NV2A colour format (xemu texture.c's
 * table). Used to hash exactly the guest bytes a decoded texture occupies, so
 * the decode only reruns when they change. 0 = unknown format. */
static uint32_t ddg_guest_bpp(uint32_t color)
{
    switch (color) {
    case 0x00: case 0x01: case 0x0B: case 0x13: case 0x19: case 0x1B: case 0x1F:
        return 1;
    case 0x02: case 0x03: case 0x04: case 0x05: case 0x10: case 0x11: case 0x17:
    case 0x1A: case 0x1C: case 0x1D: case 0x20: case 0x24: case 0x25: case 0x27:
    case 0x28: case 0x29: case 0x2C: case 0x30: case 0x31: case 0x32: case 0x35:
        return 2;
    case 0x06: case 0x07: case 0x12: case 0x1E: case 0x2E: case 0x2F: case 0x3A:
    case 0x3B:
        return 4;
    default:
        return 0;
    }
}

/* Guest bytes of level 0: pitch rows for linear textures, packed otherwise. */
static size_t ddg_guest_bytes(const Nv2aTexture *t)
{
    uint32_t b = ddg_guest_bpp(t->color);
    if (t->pitch && t->pitch >= t->width * b)
        return (size_t)t->pitch * t->height;
    return (size_t)t->width * t->height * b;
}

/* NV2A's texture format codes, the subset this path converts. The block
 * compressed ones copy straight across: NV2A DXT1/3/5 are BC1/BC2/BC3. */
static int ddg_tex_format(uint32_t color, SDL_GPUTextureFormat *fmt, uint32_t *bpp)
{
    switch (color) {
    case 0x06: case 0x07: case 0x12: case 0x1E:  /* A8R8G8B8, X8R8G8B8 (linear too) */
        *fmt = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM; *bpp = 4; return 1;
    case 0x3A:                            /* SZ_A8B8G8R8: R,G,B,A bytes */
        *fmt = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM; *bpp = 4; return 1;
    case 0x0C:                            /* DXT1 */
        *fmt = SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM; *bpp = 0; return 1;
    case 0x0E:                            /* DXT23 */
        *fmt = SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM; *bpp = 0; return 1;
    case 0x0F:                            /* DXT45 */
        *fmt = SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM; *bpp = 0; return 1;
    default:
        /* Everything else is decoded to ARGB8 by the executor's own sampler
         * (nv2a_backend_decode_texture), as the toolkit's SDL3 renderer does.
         * The 16-bit formats used to be mapped straight onto SDL formats --
         * A4R4G4B4 onto B4G4R4A4, whose packed nibble order is not the Xbox's,
         * so alpha came from another channel (docs/gpu-audit.md finding 10).
         * Decoding makes the GPU path read exactly what the CPU path samples,
         * for every format the executor knows; it returns 0 for the rest. */
        if (!ddg_guest_bpp(color))
            return 0;
        *fmt = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM; *bpp = 4; return 2;
    }
}

/* A hash of the guest bytes. Exact, not sampled: a texture that changed only
 * in the middle still has to be noticed. Four sums side by side, eight bytes
 * each a step: byte by byte (FNV-1a) this was 16% of the drawing thread on a
 * Quest 2. Only ever compared within a run. */
static uint64_t ddg_hash(const uint8_t *p, size_t n)
{
    const uint64_t m = 0x9E3779B97F4A7C15ULL;
    uint64_t h[4] = { 1469598103934665603ULL ^ n, m, ~m, 1099511628211ULL }, w[4], r;
    int k;
    for (; n >= sizeof w; p += sizeof w, n -= sizeof w) {
        memcpy(w, p, sizeof w);
        for (k = 0; k < 4; k++) {
            h[k] = (h[k] ^ w[k]) * m;
            h[k] ^= h[k] >> 32;
        }
    }
    memset(w, 0, sizeof w);
    memcpy(w, p, n);
    r = 0;
    for (k = 0; k < 4; k++) {
        h[k] = (h[k] ^ w[k]) * m;
        h[k] ^= h[k] >> 32;
        r = (r ^ h[k]) * m;
        r ^= r >> 29;
    }
    return r;
}

/* X8R8G8B8 and its swizzled twin carry no alpha, so the byte sitting in the
 * alpha slot is whatever the title left there -- usually zero. The CPU sampler
 * ORs 0xFF into it (see sample_tex's 0x1E case); uploaded raw, every texel
 * reads as fully transparent and a SRC_ALPHA blend throws the fragment away,
 * which is what made the whole window black. Same fix, same place. */
static void ddg_tex_opaque_alpha(uint8_t *p, size_t n)
{
    size_t i;
    for (i = 3; i < n; i += 4)
        p[i] = 0xFF;
}

/* Texture staging.
 *
 * The copy is recorded in the *frame's* command buffer, not one of its own.
 * SDL submits a copy-only command buffer on its own queue, and two queues with
 * no semaphore between them have no ordering whatsoever -- so a texture
 * uploaded in a separate submit can be sampled before the copy has landed,
 * which is exactly the all-black geometry this produced. The CPU path never
 * hit it because its upload and its use share one command buffer. Waiting on a
 * fence host-side does not fix it either: a host wait is not a Vulkan
 * execution dependency.
 *
 * So several uploads can be staged before one submit, each in its own slice of
 /* Texture staging.
 *
 * The copy is recorded in the *frame's* command buffer, not one of its own, so
 * several uploads can be staged before one submit, each in its own slice of one
 * long-lived transfer buffer. */
/* Defined with the read-back helpers below; the upload path needs them to write
 * the source-side twin of a GPU readback. */
static char ddg_dump_path[512];
static unsigned ddg_dump_n;

/* Texture staging lives in the ring slot (see ddg_ring), so several uploads can
 * be staged before one submit, each in its own slice of one long-lived buffer,
 * and the buffer is only recycled once the submit that used it has finished. */
/* Stage `bytes` of pixel data for one mip level of `tex` and record the copy.
 * `swz`: the source is NV2A-swizzled `bpp`-byte texels, unswizzled into the
 * staging slice. `opaque`: force the alpha byte to 0xFF (X8R8G8B8). */
static int ddg_stage_upload(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *tex,
                            uint32_t level, uint32_t w, uint32_t h, uint32_t pprow,
                            const uint8_t *src, size_t bytes, int swz, uint32_t bpp,
                            int opaque)
{
    SDL_GPUCopyPass *cp;
    uint32_t off;
    uint8_t *map;

    if (!cmd || !bytes)
        return 0;
    /* The capacity test has to be made against the ALIGNED offset, not the raw
     * cursor: the copy below writes at align16(ttb_used), which is up to 15 bytes
     * further on, so a slice that fits by the unaligned test can be written up to
     * 15 bytes past the end of the transfer buffer. A small heap overflow in the
     * path that runs on every texture upload, landing in whatever SDL allocated
     * next -- which is the shape the audio-side faults kept showing. */
    if (!ddg_ring[ddg_ring_i].ttb ||
        (uint64_t)((ddg_ring[ddg_ring_i].ttb_used + 15u) & ~15u) + bytes >
            ddg_ring[ddg_ring_i].ttb_bytes) {
        SDL_GPUTransferBufferCreateInfo tbi;
        memset(&tbi, 0, sizeof tbi);
        tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        /* Headroom so a frame's worth of textures fits in one buffer: growing
         * mid-frame would drop the slice an earlier copy in this same command
         * buffer already recorded. */
        tbi.size = (Uint32)(bytes + (8u << 20));
        if (ddg_ring[ddg_ring_i].ttb)
            ddg_retire_transfer_buffer(ddg_ring[ddg_ring_i].ttb);
        ddg_ring[ddg_ring_i].ttb = SDL_CreateGPUTransferBuffer(ddg_dev, &tbi);
        ddg_ring[ddg_ring_i].ttb_bytes =
            ddg_ring[ddg_ring_i].ttb ? tbi.size : 0;
        ddg_ring[ddg_ring_i].ttb_used = 0;
        if (!ddg_ring[ddg_ring_i].ttb)
            return 0;
    }
    off = (ddg_ring[ddg_ring_i].ttb_used + 15u) & ~15u;
    /* cycle=false: the base must stay put, or offsets recorded earlier in this
     * command buffer would point at the wrong bytes. */
    map = (uint8_t *)SDL_MapGPUTransferBuffer(ddg_dev, ddg_ring[ddg_ring_i].ttb, false);
    if (!map) return 0;
    /* Swizzled textures were uploaded raw until 12-04, as if they were linear:
     * every SZ_ format (A8R8G8B8 0x06, X8R8G8B8 0x07, A4R4G4B4 0x04, ...) reached
     * the GPU scrambled at fine scale, which keeps the average colour and loses
     * the detail -- the washed-out look (docs/gpu-audit.md finding 7). The CPU
     * sampler has always unswizzled (sample_tex: d3d8_format_is_swizzled ->
     * swizzle_offset). */
    if (swz)
        xbox_unswizzle_rect(map + off, src, w, h, bpp);
    else
        memcpy(map + off, src, bytes);
    if (opaque)
        ddg_tex_opaque_alpha(map + off, bytes);
    SDL_UnmapGPUTransferBuffer(ddg_dev, ddg_ring[ddg_ring_i].ttb);
    ddg_ring[ddg_ring_i].ttb_used = off + (uint32_t)bytes;

    cp = SDL_BeginGPUCopyPass(cmd);
    SDL_UploadToGPUTexture(
        cp,
        &(SDL_GPUTextureTransferInfo){ .transfer_buffer = ddg_ring[ddg_ring_i].ttb,
                                       .offset = off,
                                       .pixels_per_row = pprow,
                                       .rows_per_layer = 0 },
        &(SDL_GPUTextureRegion){ .texture = tex, .layer = 0, .mip_level = level,
                                 .x = 0, .y = 0, .z = 0,
                                 .w = w, .h = h, .d = 1 },
        false);
    SDL_EndGPUCopyPass(cp);
    return 1;
}

static uint8_t *ddg_decode_bc(const Nv2aTexture *t, const uint8_t *src,
                              size_t *out_len);

/* ---- mip levels ----
 *
 * NV2A keeps a swizzled or compressed texture's levels one after another, each
 * half the size of the last (at least 1x1; a compressed level at least one 4x4
 * block), with no padding between them (xemu pgraph_get_texture_length, and
 * tex_face_stride in the executor). Linear textures have one level. */
static uint32_t ddg_ilog2(uint32_t v)
{
    uint32_t r = 0;
    while (v > 1) { v >>= 1; r++; }
    return r;
}

static size_t ddg_level_bytes(uint32_t color, uint32_t w, uint32_t h)
{
    uint32_t block = d3d8_format_dxt_block_bytes(color);
    if (block)
        return (size_t)((w + 3) / 4) * ((h + 3) / 4) * block;
    return (size_t)w * h * ddg_guest_bpp(color);
}

/* How many levels the GPU texture gets: the title's count, less any that would
 * be smaller than 1x1 (xemu does the same), or 1 when mips are off or the
 * texture is linear, not a power of two, or of a format we cannot size. */
static uint32_t ddg_mip_levels(const Nv2aTexture *t)
{
    uint32_t n, lw, lh;
    if (!ddg_mips || t->pitch || t->levels <= 1)
        return 1;
    if ((t->width & (t->width - 1)) || (t->height & (t->height - 1)))
        return 1;
    if (!ddg_guest_bpp(t->color) && !d3d8_format_dxt_block_bytes(t->color))
        return 1;
    lw = ddg_ilog2(t->width);
    lh = ddg_ilog2(t->height);
    n = t->levels;
    if (n > (lw > lh ? lw : lh) + 1)
        n = (lw > lh ? lw : lh) + 1;
    return n ? n : 1;
}

/* Upload levels 1.. of a slot's texture from guest memory, each decoded the
 * same way as its level 0. */
static void ddg_upload_mips(SDL_GPUCommandBuffer *cmd, DdgTex *sl)
{
    Nv2aTexture tl = sl->src;
    uint32_t lv, w = sl->src.width, h = sl->src.height;

    for (lv = 1; lv < sl->levels; lv++) {
        uint32_t *px;
        size_t n;
        int ok = 0;

        tl.offset += (uint32_t)ddg_level_bytes(sl->src.color, w, h);
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        tl.width = w;
        tl.height = h;
        tl.levels = 1;
        n = (size_t)w * h * 4;
        if (d3d8_format_dxt_block_bytes(tl.color)) {
            size_t got = 0;
            px = (uint32_t *)ddg_decode_bc(&tl, (const uint8_t *)GUEST_PTR(tl.offset), &got);
            ok = px != NULL;
        } else {
            px = (uint32_t *)malloc(n);
            if (px && sl->decode)
                ok = nv2a_backend_decode_texture(&tl, px);
            else if (px && sl->swz) {
                xbox_unswizzle_rect((uint8_t *)px, (const uint8_t *)GUEST_PTR(tl.offset),
                                    w, h, 4);
                if (sl->opaque)
                    ddg_tex_opaque_alpha((uint8_t *)px, n);
                ok = 1;
            }
        }
        if (ok)
            ddg_stage_upload(cmd, sl->tex, lv, w, h, w, (const uint8_t *)px, n, 0, 4, 0);
        free(px);
        if (!ok)
            break;
    }
}

/* Texture staging lives in the ring slot (see ddg_ring), so several uploads can
 * be staged before one submit, each in its own slice of one long-lived buffer,
 * and the buffer is only recycled once the submit that used it has finished.
 * Level 0 comes from `src`; the other levels are re-read from guest memory. */
static int ddg_tex_upload(SDL_GPUCommandBuffer *cmd, DdgTex *sl,
                          const uint8_t *src)
{
    int ok;
    if (sl->gathered == gather_number())
        ddg_gather_flush();             /* a draw still to come needs the old texels */
    if (DDG_GATHERS)
        cmd = gather_uploads(ddg_dev);
    if (!cmd || !sl->bytes)
        return 0;
    /* Diagnostic twin of the GPU readback: keep the exact bytes handed to the
     * copy, so a garbled GPU texture can be told apart from a garbled source.
     * Only while dumping, only 32-bit, and capped by size. */
    if (ddg_dump_path[0] && sl->bpp == 4 && sl->bytes <= (2u << 20)) {
        free(sl->saved);
        sl->saved = (uint8_t *)malloc(sl->bytes);
        if (sl->saved) memcpy(sl->saved, src, sl->bytes);
    }
    ok = ddg_stage_upload(cmd, sl->tex, 0, sl->width, sl->height, sl->pprow, src,
                          sl->bytes, sl->swz, sl->bpp, sl->opaque);
    if (ok && sl->gen_mips)
        SDL_GenerateMipmapsForGPUTexture(cmd, sl->tex);   /* outside any pass */
    else if (ok && sl->levels > 1)
        ddg_upload_mips(cmd, sl);
    return ok;
}

/* Decode a block-compressed texture into freshly allocated RGBA8.
 *
 * Both the first upload and every later re-upload must go through this. The
 * texture object is created as B8G8R8A8, so uploading the guest's compressed
 * bytes into it is not a different encoding, it is garbage: four bytes of block
 * data per texel slot, read as pixels. */
static uint8_t *ddg_decode_bc(const Nv2aTexture *t, const uint8_t *src,
                              size_t *out_len)
{
    size_t rgba = (size_t)t->width * t->height * 4;
    uint32_t *d = (uint32_t *)malloc(rgba);
    uint32_t xx, yy;

    if (!d)
        return NULL;
    for (yy = 0; yy < t->height; yy++)
        for (xx = 0; xx < t->width; xx++) {
            uint32_t argb = 0xFF000000u;
            if (!d3d8_dxt_decode_texel(src, t->color, xx, yy, t->width, &argb))
                argb = 0xFF000000u;
            d[(size_t)yy * t->width + xx] = argb;
        }
    *out_len = rgba;
    return (uint8_t *)d;
}

static SDL_GPUTexture *ddg_texture(const Nv2aTexture *t, SDL_GPUCommandBuffer *cmd)
{
    SDL_GPUTextureFormat fmt;
    uint32_t bpp, stride, pprow;
    size_t bytes;
    DdgTex *slot = NULL;
    int i, fr, decode;
    Nv2aTexture lin;

    ddg_tex_hit = NULL;
    if (!t || !t->width || !t->height)
        return NULL;
    /* CONTROL1's pitch is a row pitch for linear formats only; a swizzled or
     * compressed texture carries whatever the last linear one set (seen as 256, 512
     * and 2560 for one texture). Taken at its word it discarded the title's own mip
     * chain (ddg_mip_levels) and cached one copy per stale pitch. */
    if (t->pitch && (d3d8_format_is_swizzled(t->color) || d3d8_format_dxt_block_bytes(t->color))) {
        lin = *t;
        lin.pitch = 0;
        t = &lin;
    }
    /* Surface feedback. The game renders the 3D scene into an offscreen surface
     * and then composites that surface as a texture -- measured, a 320x240
     * surface is stage 0 for more than half of all batches, and a 640x480 one is
     * next. Reading guest RAM for those gives whatever the CPU left there, not
     * what the GPU drew, which is why the composited scene came out grey. If we
     * are also rendering into this address at this size, bind the render target
     * itself. Targets are created with SAMPLER usage already for exactly this.
     *
     * Sampling the target we are currently drawing into is a feedback loop and
     * undefined, so that case falls through to the normal path.
     *
     * On by default since 12-04. It was off because the frame it produced was
     * darker (mean 0.010 against 0.153 on the title); that was before the
     * pipeline cache key and clip-rectangle clears were fixed (gpu-audit
     * findings 12, 13). Measured again 12-04: title mean 0.450 on / 0.428 off,
     * with the sun bloom and Earth glare present only with it on, and in the
     * farm the jetpack heat haze samples the 640x480 scene copy at 0x80DBE000
     * -- without feedback it read the guest's never-written copy, A=FF RGB=0,
     * and drew opaque black squares. DAH_GPU_FEEDBACK=0 for comparison. */
    if (ddg_feedback) {
        for (i = 0; i < ddg_rt_n; i++) {
            if (!ddg_rts[i].rt)
                continue;
            if (ddg_rts[i].va != (t->offset | ddg_eye) || ddg_rts[i].w != t->width ||
                ddg_rts[i].h != t->height)
                continue;
            /* Bisect: restrict feedback to one surface, so the darkening can be
             * attributed to a particular target instead of the mechanism as a
             * whole. */
            if (ddg_feedback_only && ddg_rts[i].va != ddg_feedback_only)
                continue;
            if (ddg_feedback_not && ddg_rts[i].va == ddg_feedback_not)
                continue;
            if (ddg_rts[i].rt == ddg_rt)
                break;
            ddg_n_feedback++;
            /* The paradox to settle: substituting a surface measured as all-zeros
             * with a render target measured as non-empty makes the frame ten times
             * darker. Dump the target at the instant it is bound, which separates
             * "empty at bind time" (ordering) from "bound but reads back empty"
             * (a read-while-written hazard). */
            if (ddg_feedback_dump && (ddg_n_feedback % 40000) == 0) {
                char fl[40];
                snprintf(fl, sizeof fl, "fb-%08X", ddg_rts[i].va);
                ddg_download_ppm(ddg_rts[i].rt, ddg_rts[i].w * ddg_scale,
                                 ddg_rts[i].h * ddg_scale, 4, fl);
            }
            ddg_sampled_target = 1;
            return ddg_rts[i].rt;
        }
    }
    if (ddg_tex_max && (t->width > ddg_tex_max || t->height > ddg_tex_max)) {
        DDG_TEX_SKIP(t);
        return NULL;            /* drawn untextured instead */
    }
    for (i = 0; i < DDG_TEX_SLOTS; i++)
        if (ddg_tex[i].tex && ddg_tex[i].offset == t->offset &&
            ddg_tex[i].color == t->color && ddg_tex[i].width == t->width &&
            ddg_tex[i].height == t->height && ddg_tex[i].pitch == t->pitch) {
            slot = &ddg_tex[i];
            break;
        }
    /* A surface we rasterise into changes every frame, so a cached copy of it is
     * stale by construction: the first upload saw it empty and the hash check then
     * kept the empty copy forever. Re-read those from guest memory each time.
     * Measured: with the writeback in place this took the probe pixel from
     * (39,36,34) to (100,93,88); the global TEX_NOCACHE was doing it for every
     * texture, which is far more work than this needs. */
    if (slot && ddg_surface_nocache && ddg_is_target_surface(t->offset))
        slot = NULL;
    if (slot) {
        if (!ddg_tex_pattern && !ddg_tex_nocache && slot->frame != ddg_frame_no) {
            const uint8_t *guest = (const uint8_t *)GUEST_PTR(slot->offset);
            /* The hash has to be taken over the same representation the slot was
             * created with, which for a compressed texture is the decoded RGBA.
             * Hashing the guest's compressed bytes against a hash of decoded
             * bytes never matches, so the slot re-uploaded every single frame --
             * and the re-upload path did not decode, so each frame replaced a
             * correct texture with raw block data. That is the noise: the Earth
             * maps decode exactly right on first sight and are overwritten a
             * frame later. */
            const uint8_t *hs = guest;
            size_t hn = slot->bytes;
            uint8_t *dec = NULL;
            uint64_t h;

            if (slot->decode) {
                uint64_t gh = ddg_hash(guest, ddg_guest_bytes(t));
                slot->frame = ddg_frame_no;
                if (gh != slot->ghash) {
                    uint32_t *d = (uint32_t *)malloc(slot->bytes);
                    slot->ghash = gh;
                    if (d && nv2a_backend_decode_texture(t, d)) {
                        ddg_n_tex_reup++;
                        if (!ddg_tex_noupload)
                            ddg_tex_upload(cmd, slot, (const uint8_t *)d);
                    }
                    free(d);
                }
                return (ddg_tex_hit = slot)->tex;
            }

            /* Compressed: hash the guest's block data first and decode only
             * when it changed. Decoding every texel just to hash the result
             * was ~10% of the executor thread in the farm (12-04 profile). */
            if (d3d8_format_dxt_block_bytes(t->color) && !ddg_bc_raw) {
                size_t cb = (size_t)((t->width + 3) / 4) * ((t->height + 3) / 4)
                          * d3d8_format_dxt_block_bytes(t->color);
                uint64_t gh = ddg_hash(guest, cb);
                slot->frame = ddg_frame_no;
                if (gh == slot->ghash)
                    return (ddg_tex_hit = slot)->tex;
                slot->ghash = gh;
                dec = ddg_decode_bc(t, guest, &hn);
            }
            if (dec)
                hs = dec;
            else
                hn = slot->bytes;

            h = ddg_hash(hs, hn);
            slot->frame = ddg_frame_no;
            if (h != slot->hash) {
                slot->hash = h;
                ddg_n_tex_reup++;
                if (!ddg_tex_noupload)
                    ddg_tex_upload(cmd, slot, hs);
            }
            free(dec);
        }
        return (ddg_tex_hit = slot)->tex;
    }

    fr = ddg_tex_format(t->color, &fmt, &bpp);
    decode = fr == 2;
    if (!fr) {
        if (t->color != ddg_tex_unsupported) {
            ddg_tex_unsupported = t->color;
            DDG_LOG("no conversion for texture format 0x%02X (%ux%u) -- drawing "
                    "untextured\n", t->color, t->width, t->height);
        }
        DDG_TEX_SKIP(t);
        return NULL;
    }

    /* Row stride, in BYTES, and SDL's pixels_per_row, which is in PIXELS.
     *
     * SDL passes pixels_per_row straight through to
     * VkBufferImageCopy::bufferRowLength, and Vulkan requires it to be at least
     * imageExtent.width. The old code passed pitch/4 -- bytes divided by a
     * hard-coded 4 -- which for a 128-wide A4R4G4B4 texture (pitch 256) gave 64
     * for a 128-pixel row: out of spec, and the NVIDIA driver answers that
     * with Xid 39 and a lost device, with no validation error first. NV2A
     * pitches are bytes-per-row and linear formats only, so derive both from
     * the format's own bytes-per-pixel and refuse a pitch that cannot be right.
     */
    if (bpp) {
        uint32_t natural = bpp * t->width;
        stride = t->pitch;
        if (stride < natural || stride % bpp)
            stride = natural;           /* garbage or absent pitch */
        pprow = stride / bpp;
        bytes = (size_t)stride * t->height;
    } else {
        /* Block-compressed: NV2A does not pitch these, so size them from the
         * block count. Vulkan wants bufferRowLength a multiple of the 4x4
         * block width, in texels. */
        uint32_t bw = fmt == SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM ? 8 : 16;
        pprow  = ((t->width + 3) / 4) * 4;
        stride = pprow / 4 * bw;
        bytes  = (size_t)stride * ((t->height + 3) / 4);
    }

    {
        SDL_GPUTextureCreateInfo ti;
        SDL_GPUTexture *tex;
        const uint8_t *src = (const uint8_t *)GUEST_PTR(t->offset);
        uint8_t *pat = NULL;
        int swz, gen;
        uint32_t nlev;

        /* Diagnostic: is the guest memory we are copying actually populated? A
         * texture that samples black is either zeros at this address (wrong
         * pointer) or a format we decode wrong, and this tells them apart. */
        if (ddg_tex_log > 0 && !ddg_tex_pattern) {
            size_t nz = 0, k, lim = bytes < (1u << 20) ? bytes : (1u << 20);
            for (k = 0; k < lim; k++) nz += src[k] != 0;
            DDG_LOG("tex fmt=0x%02X %ux%u pitch=%u off=0x%08X bytes=%zu "
                    "nonzero=%zu first=%02X %02X %02X %02X\n", t->color, t->width,
                    t->height, t->pitch, t->offset, bytes, nz,
                    bytes ? src[0] : 0, bytes > 1 ? src[1] : 0,
                    bytes > 2 ? src[2] : 0, bytes > 3 ? src[3] : 0);
            if (ddg_tex_raw) {
                char rp[512];
                FILE *rf;
                snprintf(rp, sizeof rp, "%s/%03d_%02X_%ux%u.raw", ddg_tex_raw,
                         ddg_tex_raw_n, t->color, t->width, t->height);
                rf = fopen(rp, "wb");
                if (rf) { fwrite(src, 1, bytes, rf); fclose(rf); }
                ddg_tex_raw_n++;
            }
            ddg_tex_log--;
        }

        if (ddg_tex_pattern) {
            /* Ignore the guest format entirely: a known gradient in a known
             * format says whether the copy path works at all. */
            uint32_t xx, yy;
            fmt = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
            bpp = 4; stride = t->width * 4; pprow = t->width;
            bytes = (size_t)stride * t->height;
            pat = (uint8_t *)malloc(bytes);
            if (!pat) { DDG_TEX_SKIP(t); return NULL; }
            for (yy = 0; yy < t->height; yy++)
                for (xx = 0; xx < t->width; xx++) {
                    uint8_t *q = pat + ((size_t)yy * pprow + xx) * 4;
                    q[0] = (uint8_t)(xx & 0xFF);
                    q[1] = (uint8_t)(yy & 0xFF);
                    q[2] = 0x80;
                    q[3] = 0xFF;
                }
            src = pat;
        }
        /* DXT1/3/5 are uploaded decoded to RGBA8, not as block-compressed
         * images.
         *
         * The guest bytes are plain linear BC1/BC3/BC5: decoded on the CPU they
         * give a clean image (the Earth maps and the starfield came out exactly
         * right), but uploaded as a compressed Vulkan image they sampled as
         * clean black, while every uncompressed texture in the same frame
         * sampled fine. Decoding to the format the rest of the pipeline already
         * samples removes the variable, and it is once per texture change, not
         * per frame -- the slot is hash-cached. DAH_GPU_BC_RAW=1 keeps the raw
         * compressed upload for comparison. */
        if (!pat && !ddg_bc_raw && d3d8_format_dxt_block_bytes(t->color)) {
            uint32_t xx, yy;
            size_t rgba = (size_t)t->width * t->height * 4;
            uint32_t *d = (uint32_t *)malloc(rgba);
            /* Same-instant raw copy. The other raw dump fires when a texture is
             * first seen, while `saved` reflects the last upload, and these
             * addresses are rewritten in place -- so the two can disagree for
             * reasons that have nothing to do with the decode. Written here, the
             * bytes and the decoded output are from one moment, and a
             * difference means the decode, not the timing. */
            if (ddg_tex_raw) {
                char rp2[512];
                FILE *rf2;
                snprintf(rp2, sizeof rp2, "%s/same_%08X_%ux%u.raw", ddg_tex_raw,
                         t->offset, t->width, t->height);
                rf2 = fopen(rp2, "wb");
                if (rf2) {
                    fwrite(src, 1,
                           (size_t)((t->width + 3) / 4) * ((t->height + 3) / 4) *
                               d3d8_format_dxt_block_bytes(t->color), rf2);
                    fclose(rf2);
                }
            }
            if (d) {
                for (yy = 0; yy < t->height; yy++)
                    for (xx = 0; xx < t->width; xx++) {
                        uint32_t argb = 0xFF000000u;
                        if (!d3d8_dxt_decode_texel(src, t->color, xx, yy,
                                                   t->width, &argb))
                            argb = 0xFF000000u;
                        d[(size_t)yy * t->width + xx] = argb;
                    }
                pat = (uint8_t *)d;
                fmt = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
                bpp = 4; stride = t->width * 4; pprow = t->width;
                bytes = rgba;
                src = pat;
            }
        }
        if (!pat && decode) {
            uint32_t *d = (uint32_t *)malloc((size_t)t->width * t->height * 4);
            if (!d || !nv2a_backend_decode_texture(t, d)) {
                free(d);
                DDG_TEX_SKIP(t);
                return NULL;
            }
            pat = (uint8_t *)d;
            fmt = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
            bpp = 4; stride = t->width * 4; pprow = t->width;
            bytes = (size_t)stride * t->height;
            src = pat;
        }
        /* Swizzled: no pitch (NV2A swizzled textures are packed, power-of-two
         * sided), so the size is the natural one and the upload unswizzles. */
        swz = !pat && bpp && d3d8_format_is_swizzled(t->color)
              && !(t->width & (t->width - 1)) && !(t->height & (t->height - 1));
        if (swz) {
            stride = bpp * t->width; pprow = t->width;
            bytes = (size_t)stride * t->height;
        }
        /* Levels: the raw path only for swizzled sources (a linear one has a
         * single level), the decoded paths always -- each level decodes alone. */
        nlev = ddg_tex_pattern ? 1 : ddg_mip_levels(t);
        if (!swz && !decode && !(d3d8_format_dxt_block_bytes(t->color) && !ddg_bc_raw))
            nlev = 1;
        gen = 0;
        /* Packed sources only (swizzled, or DXT decoded here): a linear one may
         * be a render target or video frame, rewritten every frame. */
        if (ddg_trilinear && ddg_mips && nlev == 1 && !ddg_tex_pattern
                && (swz || (d3d8_format_dxt_block_bytes(t->color) && !ddg_bc_raw))
                && (t->width > 1 || t->height > 1)
                && !(t->width & (t->width - 1)) && !(t->height & (t->height - 1))
                && fmt != SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM
                && fmt != SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM
                && fmt != SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM) {
            uint32_t lw = ddg_ilog2(t->width), lh = ddg_ilog2(t->height);
            nlev = (lw > lh ? lw : lh) + 1;
            gen = 1;
        }
        memset(&ti, 0, sizeof ti);
        ti.type = SDL_GPU_TEXTURETYPE_2D;
        ti.format = fmt;
        ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER
                 | (gen ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0);
        ti.width = t->width; ti.height = t->height;
        ti.layer_count_or_depth = 1; ti.num_levels = nlev;
        ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
        tex = SDL_CreateGPUTexture(ddg_dev, &ti);
        if (!tex) { free(pat); DDG_TEX_SKIP(t); return NULL; }

        for (i = 0; i < DDG_TEX_SLOTS; i++)
            if (!ddg_tex[i].tex) { slot = &ddg_tex[i]; break; }
        if (!slot) { slot = &ddg_tex[ddg_tex_next]; ddg_tex_next = (ddg_tex_next + 1) % DDG_TEX_SLOTS; }
        if (slot->tex)
            ddg_retire_texture(slot->tex);
        memset(slot, 0, sizeof *slot);
        slot->offset = t->offset; slot->color = t->color;
        slot->width  = t->width;  slot->height = t->height; slot->pitch = t->pitch;
        slot->fmt = fmt; slot->bpp = bpp; slot->stride = stride; slot->pprow = pprow;
        slot->opaque = (t->color == 0x07 || t->color == 0x1E) ? 1 : 0;
        slot->swz = (uint8_t)swz;
        slot->decode = (uint8_t)decode;
        slot->levels = nlev;
        slot->src = *t;
        slot->gen_mips = (uint8_t)gen;
        ddg_n_tex_made++;
        ddg_levels_seen[t->levels & 15]++;
        if (t->levels > 1 && !t->pitch) ddg_n_tex_guest_mips++;
        if (nlev > 1) ddg_n_tex_gpu_mips++;
        if (decode)
            slot->ghash = ddg_hash((const uint8_t *)GUEST_PTR(t->offset),
                                   ddg_guest_bytes(t));
        else if (d3d8_format_dxt_block_bytes(t->color) && !ddg_bc_raw)
            slot->ghash = ddg_hash((const uint8_t *)GUEST_PTR(t->offset),
                (size_t)((t->width + 3) / 4) * ((t->height + 3) / 4)
                * d3d8_format_dxt_block_bytes(t->color));
        slot->bytes = bytes;
        slot->tex = tex;
        slot->hash = ddg_hash(src, bytes);
        slot->frame = ddg_frame_no;

        ddg_n_tex++;
        if (ddg_tex_log) {
            DDG_LOG("tex #%llu fmt=0x%02X->%u %ux%u pitch=%u bpp=%u stride=%u pprow=%u "
                    "bytes=%zu\n",
                    (unsigned long long)ddg_n_tex, t->color, (unsigned)fmt,
                    t->width, t->height, t->pitch, bpp, stride, pprow, bytes);
        }

        if (!ddg_tex_noupload)
            ddg_tex_upload(cmd, slot, src);
        free(pat);
        return (ddg_tex_hit = slot)->tex;
    }
}

/* ---------------------------------------------------------------- read-back */

/* Screenshotting the desktop depends on the window being unoccluded, which is
 * not something this process controls. Reading the render target back off the
 * GPU says what the pass actually produced, which is the thing under test --
 * the blit and present were proven correct separately. */
static unsigned ddg_dump_every = 1;
static unsigned ddg_dump_seq;
static int ddg_dump_tex;

/* Download a texture and write it as a PPM. Same shape as the CPU path's
 * upload, reversed, so it tests the copy in the direction that matters. */
static void ddg_gather_flush(void)
{
    if (gather_pending() && !gather_flush(ddg_dev))
        ddg_submit_fail("gathered draws");
}

static void ddg_download_ppm(SDL_GPUTexture *tex, uint32_t w, uint32_t h,
                             uint32_t bpp, const char *label)
{
    ddg_gather_flush();
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUCopyPass *cp;
    SDL_GPUTransferBuffer *tb;
    SDL_GPUTransferBufferCreateInfo tbi;
    SDL_GPUTextureRegion reg;
    SDL_GPUTextureTransferInfo tr;
    SDL_GPUFence *f;
    const uint8_t *px;
    char path[600];
    FILE *fp;
    uint32_t x, y;

    memset(&tbi, 0, sizeof tbi);
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    tbi.size = w * h * bpp;
    tb = SDL_CreateGPUTransferBuffer(ddg_dev, &tbi);
    if (!tb) return;
    cmd = SDL_AcquireGPUCommandBuffer(ddg_dev);
    if (!cmd) { SDL_ReleaseGPUTransferBuffer(ddg_dev, tb); return; }

    memset(&reg, 0, sizeof reg);
    reg.texture = tex; reg.w = w; reg.h = h; reg.d = 1;
    memset(&tr, 0, sizeof tr);
    tr.transfer_buffer = tb; tr.pixels_per_row = w;

    cp = SDL_BeginGPUCopyPass(cmd);
    SDL_DownloadFromGPUTexture(cp, &reg, &tr);
    SDL_EndGPUCopyPass(cp);
    f = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!f) { SDL_ReleaseGPUTransferBuffer(ddg_dev, tb); return; }
    /* Fourth argument is the fence COUNT, not a timeout --
     * SDL_WaitForGPUFences(device, waitAll, fences, numFences). Passing a
     * number of seconds here reads past the array; the old fence code got away
     * with it only because 1.0 converts to 1. */
    if (!SDL_WaitForGPUFences(ddg_dev, true, &f, 1)) {
        SDL_ReleaseGPUFence(ddg_dev, f);
        SDL_ReleaseGPUTransferBuffer(ddg_dev, tb);
        return;
    }
    SDL_ReleaseGPUFence(ddg_dev, f);
    px = (const uint8_t *)SDL_MapGPUTransferBuffer(ddg_dev, tb, false);
    if (!px) { SDL_ReleaseGPUTransferBuffer(ddg_dev, tb); return; }

    snprintf(path, sizeof path, "%s.%s.%04u.ppm", ddg_dump_path, label, ddg_dump_seq++);
    fp = fopen(path, "wb");
    if (fp) {
        fprintf(fp, "P6\n%u %u\n255\n", w, h);
        for (y = 0; y < h; y++) {
            const uint8_t *row = px + (size_t)y * w * bpp;
            for (x = 0; x < w; x++)
                fwrite(row + x * bpp, 1, 3, fp);   /* B,G,R -> R,G,B */
        }
        fclose(fp);
        DDG_LOG("dumped %s %ux%u -> %s\n", label, w, h, path);
    }
    SDL_UnmapGPUTransferBuffer(ddg_dev, tb);
    SDL_ReleaseGPUTransferBuffer(ddg_dev, tb);
}

void dah_gpu_draw_dump(void)
{
    if (!ddg_dump_path[0] || !ddg_rt || !ddg_rt_w || !ddg_rt_h)
        return;
    if ((ddg_dump_n++ % ddg_dump_every) != 0)
        return;
    ddg_download_ppm(ddg_rt, ddg_rt_w * ddg_scale, ddg_rt_h * ddg_scale, 4, "rt");
    /* Every target, not just the current one. The Earth draws into an offscreen
     * 320x240 surface and the composite samples it, so the question "what is in
     * that surface?" can only be answered by reading that surface back. */
    {
        int i;
        for (i = 0; i < ddg_rt_n; i++) {
            char lab[32];
            if (!ddg_rts[i].rt || ddg_rts[i].rt == ddg_rt)
                continue;
            snprintf(lab, sizeof lab, "rt-%08X-%ux%u", ddg_rts[i].va,
                     ddg_rts[i].w, ddg_rts[i].h);
            ddg_download_ppm(ddg_rts[i].rt, ddg_rts[i].w * ddg_scale,
                             ddg_rts[i].h * ddg_scale, 4, lab);
        }
    }
    /* Read the big scene maps back off the GPU. The guest bytes for these decode
     * correctly on the CPU (Earth maps and a starfield), so if the GPU copy is
     * black the fault is in the upload or the binding, and if it is a clean image
     * the fault is in how the batch samples it. */
    if (ddg_dump_tex) {
        int i, shown = 0;
        for (i = 0; i < DDG_TEX_SLOTS && shown < 80; i++) {
            if (!ddg_tex[i].tex || ddg_tex[i].bpp != 4)
                continue;
            if (ddg_tex[i].fmt != SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM)
                continue;
            if (ddg_tex[i].width < 64 || ddg_tex[i].height < 64)
                continue;
            char lab[32];
            /* Keyed on the guest address, not the cache slot: the CPU path's
             * RECOMP_TEX_DUMP names its files by address too, so the same
             * texture can be compared on both sides. */
            snprintf(lab, sizeof lab, "tex%02X-%ux%u-%08X", ddg_tex[i].color,
                     ddg_tex[i].width, ddg_tex[i].height, ddg_tex[i].offset);
            ddg_download_ppm(ddg_tex[i].tex, ddg_tex[i].width, ddg_tex[i].height,
                             4, lab);
            if (ddg_tex[i].saved) {
                char sp[600];
                FILE *sf;
                uint32_t q;
                snprintf(sp, sizeof sp, "%s.src%02X-%ux%u-%08X.ppm", ddg_dump_path,
                         ddg_tex[i].color, ddg_tex[i].width, ddg_tex[i].height,
                         ddg_tex[i].offset);
                sf = fopen(sp, "wb");
                if (sf) {
                    fprintf(sf, "P6\n%u %u\n255\n", ddg_tex[i].width,
                            ddg_tex[i].height);
                    for (q = 0; q < ddg_tex[i].width * ddg_tex[i].height; q++) {
                        const uint8_t *p = ddg_tex[i].saved + (size_t)q * 4;
                        fputc(p[2], sf); fputc(p[1], sf); fputc(p[0], sf);
                    }
                    fclose(sf);
                }
            }
            shown++;
        }
    }
}

/* ---------------------------------------------------------------- entry points */

int dah_gpu_draw_init(SDL_GPUDevice *dev)
{
    ddg_dev = dev;
    if (ddg_env("DAH_GPU_DEPTH32") ||
        !SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT,
                                      SDL_GPU_TEXTURETYPE_2D,
                                      SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
        ddg_depth_fmt = SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
        DDG_LOG("depth format: D32_FLOAT_S8_UINT%s\n",
                ddg_env("DAH_GPU_DEPTH32") ? " (DAH_GPU_DEPTH32)" : " (no D24S8 on this device)");
    }
    ddg_skip_depth = ddg_env("DAH_GPU_SKIP_DEPTH");
    ddg_skip_tex   = ddg_env("DAH_GPU_SKIP_TEX");
    ddg_skip_draw  = ddg_env("DAH_GPU_SKIP_DRAW");
    ddg_skip_vb    = ddg_env("DAH_GPU_SKIP_VB");
    ddg_skip_blit  = ddg_env("DAH_GPU_SKIP_BLIT");
    ddg_tex_noupload = ddg_env("DAH_GPU_TEX_NOUPLOAD");
    ddg_tex_norel    = ddg_env("DAH_GPU_TEX_NOREL");
    ddg_tex_nocache  = ddg_env("DAH_GPU_TEX_NOCACHE");
    {
        const char *dp = getenv("DAH_GPU_DUMP");
        if (dp && dp[0]) {
            snprintf(ddg_dump_path, sizeof ddg_dump_path, "%s", dp);
            {
                const char *ev = getenv("DAH_GPU_DUMP_EVERY");
                if (ev && ev[0]) ddg_dump_every = (unsigned)strtoul(ev, NULL, 0) | 1u;
            }
        }
    }
    ddg_dump_tex = ddg_env("DAH_GPU_DUMPTEX");
    ddg_no_blend = ddg_env("DAH_GPU_NO_BLEND");
    ddg_no_depth = ddg_env("DAH_GPU_NO_DEPTH");
    ddg_tex_only = ddg_env("DAH_GPU_TEX_ONLY");
    ddg_tex_pattern = ddg_env("DAH_GPU_TEX_PATTERN");
    ddg_uv_debug = ddg_env("DAH_GPU_UV_DEBUG");
    ddg_tex_flat = ddg_env("DAH_GPU_TEX_FLAT");
    ddg_col_flat = ddg_env("DAH_GPU_COL_FLAT");
    { const char *lg = getenv("DAH_GPU_TEX_LOG");
      ddg_tex_log = (lg && lg[0]) ? (int)strtoul(lg, NULL, 0) : 0;
      ddg_tex_raw = getenv("DAH_GPU_TEX_RAW");
      ddg_bc_raw = ddg_env("DAH_GPU_BC_RAW");
      { const char *bl = getenv("DAH_GPU_BATCH_LOG");
        ddg_batch_log = (bl && bl[0]) ? (int)strtoul(bl, NULL, 0) : 0;
        { const char *be = getenv("DAH_GPU_BATCH_EVERY");
          if (be && be[0]) { ddg_batch_every = (int)strtoul(be, NULL, 0);
                             if (ddg_batch_every < 1) ddg_batch_every = 1; } } }
      { const char *ba = getenv("DAH_GPU_BATCH_AT");
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        ddg_t0 = (double)ts.tv_sec + ts.tv_nsec / 1e9;
        if (ba && ba[0]) ddg_batch_at = strtod(ba, NULL); }
      { const char *bl = getenv("DAH_GPU_BIND_LOG");
        ddg_bind_log = (bl && bl[0]) ? (int)strtoul(bl, NULL, 0) : 0; }
      { const char *bl = getenv("DAH_GPU_BLEND_STATE");
        if (bl && bl[0]) ddg_blend_state = (int)strtol(bl, NULL, 0); }
      { const char *pe = getenv("DAH_GPU_PERSP");
        if (pe && pe[0] == '0') ddg_persp = 0; }
      { const char *rc = getenv("DAH_GPU_COMBINE_RC");
        if (rc && rc[0]) ddg_rc_enable = (int)strtol(rc, NULL, 0);
        ddg_rc_log = (rc && rc[0]) ? 3 : 0;
        { const char *rl = getenv("DAH_GPU_RC_LOG");   /* dump N compiled programs */
          if (rl && rl[0]) ddg_rc_log = (int)strtol(rl, NULL, 0); } }
      { const char *v1 = getenv("DAH_GPU_V1");
        if (v1 && v1[0]) ddg_v1_alias = (int)strtol(v1, NULL, 0); }
      ddg_v0_white = ddg_env("DAH_GPU_V0_WHITE");
      { const char *bl = getenv("DAH_GPU_TEX_DUP");
        ddg_tex_dup = (bl && bl[0]) ? 1 : 0; }
      { const char *bl = getenv("DAH_GPU_SKIP_MULTI");
        ddg_skip_multi = (bl && bl[0]) ? 1 : 0; }
      /* Draw only batches whose stage 0 is this guest address. Lets one texture
       * be isolated on screen, which is the only way to tell "this batch draws
       * the sphere correctly but a later batch covers it" from "this batch never
       * draws the sphere at all". */
      { const char *ot = getenv("DAH_GPU_ONLY_TEX");
        if (ot && ot[0]) ddg_only_tex = (uint32_t)strtoul(ot, NULL, 0); }
      { const char *se = getenv("DAH_GPU_STENCIL");
        if (se && se[0] == '0') ddg_stencil_on = 0; }
      { const char *fd = getenv("DAH_GPU_FOG_DBG");
        if (fd && fd[0]) ddg_fog_dbg = (int)strtol(fd, NULL, 0); }
      { const char *ht = getenv("DAH_GPU_HIDE_TEX");
        if (ht && ht[0]) ddg_hide_tex = (uint32_t)strtoul(ht, NULL, 0); }
      { const char *fb = getenv("DAH_GPU_FEEDBACK");
        if (fb && fb[0]) ddg_feedback = (int)strtol(fb, NULL, 0); }
      { const char *ga = getenv("DAH_GPU_GATHER");
        ddg_gather = ga && ga[0] ? (int)strtol(ga, NULL, 0) : dah_vr_armed(); }
      { const char *vl = getenv("DAH_GPU_VERT_LOG");
        if (vl && vl[0]) ddg_vert_log = (int)strtol(vl, NULL, 0); }
      { const char *dm = getenv("DAH_GPU_DEPTH_MAP");
        if (dm && dm[0]) ddg_depth_map = (int)strtol(dm, NULL, 0); }
      /* The depth target is loaded rather than cleared once it has been opened, so
       * depth persisted across frames and kept the nearest value ever written. The
       * title clears its zeta surface per frame, and matching that is what made the
       * depth mapping safe: mapping alone put geometry at 0.0625 and then let stale
       * depth from earlier frames reject it. Cleared per frame, mapped and unmapped
       * now agree to four decimals (0.152607 against 0.152609), which is the check
       * that the mapping is not changing the picture -- it is just making the depth
       * test mean something. */
      { const char *de = getenv("DAH_GPU_DEPTH_CLEAR_EACH");
        if (de && de[0]) ddg_depth_clear_each = (int)strtol(de, NULL, 0); }
      /* The title's own depth clear value is not exposed in Nv2aRenderState, so
       * this exists to find it empirically: with the depth mapping on, whichever
       * clear value puts the scene back is the one the title expects. */
      { const char *dc = getenv("DAH_GPU_DEPTH_CLEAR");
        if (dc && dc[0]) ddg_depth_clear = (float)strtod(dc, NULL); }
      /* Which batches actually cover a chosen pixel, as "x,y". Every attempt to
       * identify the Earth batch started from a texture address, and every
       * texture-address identification so far has been wrong. This starts from the
       * pixel instead. */
      { const char *fn = getenv("DAH_GPU_FEEDBACK_NOT");
        if (fn && fn[0]) ddg_feedback_not = (uint32_t)strtoul(fn, NULL, 0); }
      { const char *fo = getenv("DAH_GPU_FEEDBACK_ONLY");
        if (fo && fo[0]) ddg_feedback_only = (uint32_t)strtoul(fo, NULL, 0); }
      /* ddg_env() returns 0 for both "unset" and "set to 0", so a ternary on it
       * silently turns an explicit 0 back into the default. Read the variable
       * itself: presence decides, value selects. */
      { const char *e;
        if ((e = getenv("DAH_GPU_CULL"))) ddg_cull_on = (int)strtol(e, NULL, 0);
        if ((e = getenv("DAH_GPU_DW")))   ddg_dw_on   = (int)strtol(e, NULL, 0);
        if ((e = getenv("DAH_GPU_FACE"))) ddg_face_on = (int)strtol(e, NULL, 0);
        if ((e = getenv("DAH_GPU_PIPE_NOCACHE"))) ddg_pipe_nocache = (int)strtol(e, NULL, 0);
        if ((e = getenv("DAH_GPU_ATEST"))) ddg_atest_on = (int)strtol(e, NULL, 0);
        /* Force the test parameters: the way to tell "implemented and inert" from
         * "silently not wired up" is to set a reference that discards almost
         * everything and watch the frame go away. */
        if ((e = getenv("DAH_GPU_ATEST_REF"))) ddg_force_ref = (uint32_t)strtol(e, NULL, 0);
        if ((e = getenv("DAH_GPU_ATEST_FUNC"))) ddg_force_func = (uint32_t)strtol(e, NULL, 0); }
      ddg_pipe_nocache = ddg_env("DAH_GPU_PIPE_NOCACHE");
      ddg_stat = ddg_env("DAH_GPU_STAT");
      ddg_surface_nocache = ddg_env("DAH_GPU_SURFACE_NOCACHE");
      { const char *r = getenv("DAH_GPU_RES_SCALE");
        if (r && r[0]) ddg_scale = (uint32_t)strtoul(r, NULL, 0);
        if (ddg_scale < 1) ddg_scale = 1;
        if (ddg_scale > 4) ddg_scale = 4; }
      ddg_trilinear = ddg_env("DAH_GPU_TRILINEAR");
      { const char *ms = getenv("DAH_GPU_MSAA");
        int n = ms && ms[0] ? (int)strtol(ms, NULL, 0) : 1;
        SDL_GPUSampleCount c = n >= 8 ? SDL_GPU_SAMPLECOUNT_8 : n >= 4 ? SDL_GPU_SAMPLECOUNT_4
                             : n >= 2 ? SDL_GPU_SAMPLECOUNT_2 : SDL_GPU_SAMPLECOUNT_1;
        /* Fall back a step at a time to what the device offers for both the
         * colour and the depth format. */
        while (c != SDL_GPU_SAMPLECOUNT_1 &&
               !(SDL_GPUTextureSupportsSampleCount(ddg_dev, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, c) &&
                 SDL_GPUTextureSupportsSampleCount(ddg_dev, ddg_depth_fmt, c)))
            c = (SDL_GPUSampleCount)(c - 1);
        ddg_samples = c;
        if (n > 1)
            DDG_LOG("MSAA: asked for %d, using %d samples\n", n, 1 << (int)c); }
      { const char *m = getenv("DAH_GPU_MIPS");
        if (m && m[0]) ddg_mips = m[0] != '0'; }
      { const char *a = getenv("DAH_GPU_ANISO");
        if (a && a[0]) ddg_aniso = (int)strtol(a, NULL, 0);
        if (ddg_aniso > 16) ddg_aniso = 16; }
      ddg_rc_baked = ddg_env("DAH_GPU_RC_BAKED");
      { const char *a = getenv("DAH_GPU_A2C"), *m = getenv("DAH_GPU_MIP_BIAS");
        if (a && a[0]) ddg_a2c = a[0] != '0';
        if (m && m[0]) ddg_mip_bias = (float)atof(m);
        DDG_LOG("alpha to coverage %d, mip bias %.2f\n",
                ddg_a2c && ddg_samples != SDL_GPU_SAMPLECOUNT_1, ddg_mip_bias); }
      ddg_feedback_dump = ddg_env("DAH_GPU_FEEDBACK_DUMP");
      ddg_rt_persist = ddg_env("DAH_GPU_RT_PERSIST");
      ddg_skip_additive = ddg_env("DAH_GPU_SKIP_ADDITIVE");
      { const char *bt = getenv("DAH_GPU_BATCH_TARGET");
        if (bt && bt[0]) ddg_batch_target = (uint32_t)strtoul(bt, NULL, 0); }
      { const char *bo = getenv("DAH_GPU_BATCH_OF");
        if (bo && bo[0]) ddg_batch_of = (uint32_t)strtoul(bo, NULL, 0); }
      { const char *sx = getenv("DAH_GPU_SKIP_TEX");
        if (sx && sx[0]) ddg_drop_tex = (uint32_t)strtoul(sx, NULL, 0); }
      { const char *dt = getenv("DAH_GPU_DUMP_TARGET");
        if (dt && dt[0]) ddg_dump_target = (uint32_t)strtoul(dt, NULL, 0); }
      { const char *pp = getenv("DAH_GPU_PROBE");
        if (pp && pp[0]) {
            float ax = 0.0f, ay = 0.0f;
            if (sscanf(pp, "%f%*[, ]%f", &ax, &ay) == 2) {
                ddg_probe_x = ax; ddg_probe_y = ay; ddg_probe_on = 1;
            }
        } }
      { const char *bl = getenv("DAH_GPU_MAX_TEX");
        if (bl && bl[0]) { ddg_max_tex = (int)strtoul(bl, NULL, 0);
                           if (ddg_max_tex < 1) ddg_max_tex = 1;
                           if (ddg_max_tex > 4) ddg_max_tex = 4; } } }
    {
        const char *mx = getenv("DAH_GPU_TEX_MAX");
        if (mx && mx[0]) ddg_tex_max = (unsigned)strtoul(mx, NULL, 0);
    }
    {
        const char *fc = getenv("DAH_GPU_FORCE_CLEAR");
        if (fc && fc[0]) {
            ddg_force_clear = (unsigned)strtoul(fc, NULL, 0);
            ddg_force_clear_set = 1;
        }
    }
    if (ddg_skip_depth || ddg_skip_tex || ddg_skip_draw || ddg_skip_vb || ddg_skip_blit
        || ddg_tex_noupload || ddg_tex_norel || ddg_tex_nocache || ddg_no_blend
        || ddg_no_depth || ddg_tex_only || ddg_uv_debug || ddg_tex_flat
                || ddg_force_clear_set || ddg_tex_pattern || ddg_tex_max)
        DDG_LOG("switches: depth=%d tex=%d draw=%d vb=%d blit=%d noup=%d norel=%d "
                "nocache=%d noblend=%d nodepth=%d texonly=%d uvdbg=%d fclear=0x%X "
                "texmax=%u pattern=%d flat=%d\n",
                ddg_skip_depth, ddg_skip_tex, ddg_skip_draw, ddg_skip_vb,
                ddg_skip_blit, ddg_tex_noupload, ddg_tex_norel, ddg_tex_nocache,
                ddg_no_blend, ddg_no_depth, ddg_tex_only, ddg_uv_debug,
                ddg_force_clear, ddg_tex_max, ddg_tex_pattern, ddg_tex_flat);
    if (!ddg_compile(SDL_GPU_SHADERSTAGE_VERTEX, ddg_vert_src, 0, &ddg_vs) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_plain_src, 0,
                     &ddg_fs_plain) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_tex_src, 1,
                     &ddg_fs_tex) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_texonly_src, 1,
                     &ddg_fs_texonly) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_uv_src, 0,
                     &ddg_fs_uv) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_flat_src, 0,
                     &ddg_fs_flat) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_col_src, 0,
                     &ddg_fs_col) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_tex2_src, 2,
                     &ddg_fs_tex2) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_tex3_src, 3,
                     &ddg_fs_tex3) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_tex4_src, 4,
                     &ddg_fs_tex4)) {
        ddg_failed = 1;
        return 0;
    }
    ddg_warm_start();
    /* The window's present pass (dah_gpu_draw_present). Not fatal: without it
     * the window shows the CPU snapshot as before. */
    {
        int ubos = ddg_compile_ubos;
        if (!ddg_compile(SDL_GPU_SHADERSTAGE_VERTEX, ddg_p_vs_src, 0, &ddg_p_vs))
            ddg_p_vs = NULL;
        ddg_compile_ubos = 1;
        if (!ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_p_fs_src, 1, &ddg_p_fs))
            ddg_p_fs = NULL;
        ddg_compile_ubos = ubos;
    }
    {
        SDL_GPUSamplerCreateInfo si;
        memset(&si, 0, sizeof si);
        si.min_filter = si.mag_filter = SDL_GPU_FILTER_NEAREST;
        si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        si.address_mode_u = si.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        ddg_samp_near = SDL_CreateGPUSampler(ddg_dev, &si);
        si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
        ddg_samp_lin = SDL_CreateGPUSampler(ddg_dev, &si);
        {
            static const SDL_GPUSamplerAddressMode modes[3] = {
                SDL_GPU_SAMPLERADDRESSMODE_REPEAT,
                SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
                SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT,
            };
            int li, u, v;
            for (li = 0; li < 2; li++) {
                si.min_filter = si.mag_filter =
                    li ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST;
                for (u = 0; u < 3; u++)
                    for (v = 0; v < 3; v++) {
                        si.address_mode_u = modes[u];
                        si.address_mode_v = modes[v];
                        ddg_samps[li][u][v] = SDL_CreateGPUSampler(ddg_dev, &si);
                    }
            }
        }
    }
    if (!ddg_samp_near || !ddg_samp_lin) { ddg_failed = 1; return 0; }
    ddg_blend_seed();
    ddg_active = 1;
/* Isolated check of the one thing the black screen points at: a texture that
 * is uploaded, bound at fragment slot 0 and sampled. Guest memory, the
 * executor and the swapchain are all out of the way here, so a black readback
 * is the binding and nothing else. Needs DAH_GPU_DUMP to write the pictures.
 * Run with DAH_GPU_SELFTEST=1, alongside DAH_GPU_DUMP. */
if (ddg_env("DAH_GPU_SELFTEST")) do {
    enum { W = 64, H = 64 };
    static const float verts[30] = {
        -1.0f, -1.0f, 0.5f, 1.0f,  1,1,1,1,  0.0f, 0.0f,
         3.0f, -1.0f, 0.5f, 1.0f,  1,1,1,1,  2.0f, 0.0f,
        -1.0f,  3.0f, 0.5f, 1.0f,  1,1,1,1,  0.0f, 2.0f,
    };
    uint8_t fill[W * H * 4];
    DdgTex sl;
    SDL_GPUTextureCreateInfo ti;
    SDL_GPUBufferCreateInfo bi;
    SDL_GPUTransferBufferCreateInfo tbi;
    SDL_GPUTexture *tex, *rt;
    SDL_GPUBuffer *vb;
    SDL_GPUTransferBuffer *tb;
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUCopyPass *cp;
    SDL_GPURenderPass *rp;
    SDL_GPUGraphicsPipeline *pipe;

    memset(fill, 0, sizeof fill);
    for (size_t i = 0; i < sizeof fill; i += 4) {
        fill[i] = 0x40; fill[i+1] = 0x80; fill[i+2] = 0xC0; fill[i+3] = 0xFF;
    }

    memset(&ti, 0, sizeof ti);
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = W; ti.height = H;
    ti.layer_count_or_depth = 1; ti.num_levels = 1;
    ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    tex = SDL_CreateGPUTexture(ddg_dev, &ti);

    memset(&ti, 0, sizeof ti);
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    ti.width = W; ti.height = H;
    ti.layer_count_or_depth = 1; ti.num_levels = 1;
    ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    rt = SDL_CreateGPUTexture(ddg_dev, &ti);

    memset(&bi, 0, sizeof bi);
    bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    bi.size = sizeof verts;
    vb = SDL_CreateGPUBuffer(ddg_dev, &bi);

    pipe = ddg_pipeline(1, 0, 0, NULL);
    if (!tex || !rt || !vb || !pipe) {
        DDG_LOG("selftest: setup failed tex=%p rt=%p vb=%p pipe=%p: %s\n",
                (void *)tex, (void *)rt, (void *)vb, (void *)pipe, SDL_GetError());
        break;
    }

    memset(&tbi, 0, sizeof tbi);
    tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbi.size = sizeof verts;
    tb = SDL_CreateGPUTransferBuffer(ddg_dev, &tbi);
    if (!tb) break;

    cmd = SDL_AcquireGPUCommandBuffer(ddg_dev);
    if (!cmd) { SDL_ReleaseGPUTransferBuffer(ddg_dev, tb); break; }

    memset(&sl, 0, sizeof sl);
    sl.tex = tex; sl.width = W; sl.height = H; sl.pprow = W; sl.bytes = sizeof fill;
    if (!ddg_tex_upload(cmd, &sl, fill))
        DDG_LOG("selftest: texture upload failed\n");

    {
        float *map = (float *)SDL_MapGPUTransferBuffer(ddg_dev, tb, true);
        if (map) {
            memcpy(map, verts, sizeof verts);
            SDL_UnmapGPUTransferBuffer(ddg_dev, tb);
            cp = SDL_BeginGPUCopyPass(cmd);
            SDL_UploadToGPUBuffer(cp,
                &(SDL_GPUTransferBufferLocation){ .transfer_buffer = tb, .offset = 0 },
                &(SDL_GPUBufferRegion){ .buffer = vb, .offset = 0,
                                        .size = sizeof verts },
                false);
            SDL_EndGPUCopyPass(cp);
        }
    }

    rp = SDL_BeginGPURenderPass(cmd,
        &(SDL_GPUColorTargetInfo){ .texture = rt, .clear_color = { 0, 0, 0, 0 },
                                   .load_op = SDL_GPU_LOADOP_CLEAR,
                                   .store_op = SDL_GPU_STOREOP_STORE },
        1, NULL);
    SDL_BindGPUGraphicsPipeline(rp, pipe);
    SDL_SetGPUViewport(rp, &(SDL_GPUViewport){ .w = (float)W, .h = (float)H,
                                              .min_depth = 0.0f, .max_depth = 1.0f });
    SDL_SetGPUScissor(rp, &(SDL_Rect){ .w = W, .h = H });
    SDL_BindGPUVertexBuffers(rp, 0,
        &(SDL_GPUBufferBinding){ .buffer = vb, .offset = 0 }, 1);
    SDL_BindGPUFragmentSamplers(rp, 0,
        &(SDL_GPUTextureSamplerBinding){ .texture = tex, .sampler = ddg_samp_lin }, 1);
    SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
    SDL_EndGPURenderPass(rp);
    if (!SDL_SubmitGPUCommandBuffer(cmd))
        DDG_LOG("selftest: submit failed: %s\n", SDL_GetError());

    ddg_download_ppm(tex, W, H, 4, "st-tex");
    ddg_download_ppm(rt,  W, H, 4, "st-rt");
    DDG_LOG("selftest: wrote st-tex / st-rt (expect BGR 40 80 C0)\n");
    SDL_ReleaseGPUTransferBuffer(ddg_dev, tb);
    SDL_ReleaseGPUBuffer(ddg_dev, vb);
    SDL_ReleaseGPUTexture(ddg_dev, rt);
    SDL_ReleaseGPUTexture(ddg_dev, tex);
} while (0);

    DDG_LOG("GPU draw path enabled\n");
    return 1;
}

int dah_gpu_draw_frame_ready(void) { return ddg_frame_ready; }

/* What the back end can actually rasterise right now. Anything refused goes to
 * the CPU rasteriser unchanged, so this list only ever costs speed -- which is
 * the point: the GPU path can grow a state combination at a time and the
 * picture never breaks on the way. */
int dah_gpu_draw_accepts(const Nv2aSurface *s, const Nv2aRenderState *rs,
                         const Nv2aTexture *tex)
{
    SDL_GPUTextureFormat f;
    uint32_t bpp;

    (void)rs;
    if (!s || !s->color_va || s->bytes_per_pixel != 4) {
        ddg_n_reject++;
        return 0;               /* the render target format assumes 32-bit */
    }
    if (s->width < 2 || s->height < 2) { ddg_n_reject++; return 0; }
    if (tex && tex->offset) {
        const char *nt = getenv("DAH_GPU_NO_TEX");
        if (nt && nt[0] != '0') { ddg_n_reject++; return 0; }
        if (!tex->width || !tex->height || !ddg_tex_format(tex->color, &f, &bpp)) {
            ddg_n_reject++;
            ddg_fmt_reject[tex->color & 0xFF]++;
            return 0;           /* a format we cannot upload yet */
        }
    }
    return 1;
}

int dah_gpu_draw_enabled(void) { return ddg_active && !ddg_failed; }

void dah_gpu_draw_set_clear(uint32_t argb) { ddg_clear_rgba = argb; }

void dah_gpu_draw_frame_end(void)
{
    ddg_frame_no++;
    if (ddg_batch_at > 0 && ddg_batch_at_state < 2) {
        struct timespec ts;
        double t;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        t = (double)ts.tv_sec + ts.tv_nsec / 1e9 - ddg_t0;
        if (ddg_batch_at_state == 0 && t >= ddg_batch_at) {
            ddg_batch_at_state = 1;
            ddg_batch_log = 1 << 30;
            ddg_batch_every = 1;
            DDG_LOG("=== batch log: frame %lu at %.2fs ===\n",
                    (unsigned long)ddg_frame_no, t);
        } else if (ddg_batch_at_state == 1) {
            ddg_batch_at_state = 2;
            ddg_batch_log = 0;
            DDG_LOG("=== batch log end ===\n");
        }
    }
    if (ddg_frame_no % 600 == 0) {
        char list[512];
        size_t used = 0;
        int k;
        list[0] = 0;
        for (k = 0; k < 256 && used < sizeof list - 32; k++)
            if (ddg_fmt_reject[k])
                used += (size_t)snprintf(list + used, sizeof list - used,
                                         " 0x%02X:%lu", k, ddg_fmt_reject[k]);
        if (used)
            DDG_LOG("draws refused by texture format (cumulative):%s\n", list);
        /* Texture filters the title asked for (docs/graphics-improvement-plan.md):
         * min/mag codes, 1 BOX (point) 2 TENT (linear) 3-4 nearest mip 5-6
         * blended mips 7 convolution. Every 3000 flips. */
        if (ddg_mips && ddg_frame_no % 3000 == 0) {
            int mi, ma;
            list[0] = 0;
            used = 0;
            for (mi = 0; mi < 8; mi++)
                for (ma = 0; ma < 8 && used < sizeof list - 32; ma++)
                    if (ddg_filter_seen[mi][ma])
                        used += (size_t)snprintf(list + used, sizeof list - used,
                                                 " min%d/mag%d:%lu", mi, ma,
                                                 ddg_filter_seen[mi][ma]);
            {
                int k, multi = 0, live = 0;
                for (k = 0; k < DDG_TEX_SLOTS; k++)
                    if (ddg_tex[k].tex) {
                        live++;
                        multi += ddg_tex[k].src.levels > 1 && ddg_tex[k].src.pitch == 0;
                    }
                DDG_LOG("texture filters (cumulative):%s; samplers %d; cached textures "
                        "%d, %d with mip levels in guest memory\n", list,
                        ddg_samp_cache_n, live, multi);
                DDG_LOG("textures made %lu: %lu with guest mip levels, %lu with GPU mip "
                        "levels; levels field 0:%lu 1:%lu 2+:%lu\n", ddg_n_tex_made,
                        ddg_n_tex_guest_mips, ddg_n_tex_gpu_mips, ddg_levels_seen[0],
                        ddg_levels_seen[1], ddg_n_tex_made - ddg_levels_seen[0] - ddg_levels_seen[1]);
            }
        }
    }
    /* No SDL_WaitForGPUIdle here. It waits for the *whole device*, which
     * includes swapchain images the window thread has acquired but not yet
     * presented -- so the poll thread waits for the window thread, which is
     * waiting for the poll thread, and the title freezes at whatever flip it
     * reached. Ordering is done with a fence on the last submit instead, and
     * the window thread waits on that with a timeout.
     * One wait per frame, not per batch, still holds -- it just moved. */
    ddg_gather_flush();
    dah_vr_frame_end();
    if (*ddg_open_cur) {
        ddg_frame_ready = 1;
        *ddg_open_cur = 0;
    }
    /* A flip ends the frame for every back buffer, not only the one just drawn. */
    for (int i = 0; i < ddg_rt_n; i++)
        ddg_rts[i].open = 0;
}

/* NV097_CLEAR_SURFACE on the GPU target: depth, stencil and colour, with the
 * title's own clear values (xemu pgraph clear_surface). Until 12-04 only the
 * clear colour was remembered and depth/stencil clears were dropped; wiping
 * depth before every batch hid that (finding 11), and once depth persisted
 * the HUD failed its depth test against the scene (docs/gpu-audit.md
 * finding 12). The hardware clears the clip rectangle only. A render-pass
 * clear covers the whole attachment, so a clip that covers the target uses
 * one; any smaller clip -- more than half of them in the farm, the HUD's
 * among them -- draws a scissored full-screen triangle that writes the clear
 * values instead (ddg_clear_rect). */
static unsigned long ddg_n_clear, ddg_n_clear_partial;

/* Clear-by-drawing: z from a vertex uniform, colour from a fragment uniform,
 * depth test ALWAYS, stencil REPLACE with the reference set to the clear
 * value. One pipeline per (colour mask, depth, stencil) = 64 at most. */
static const char *ddg_clear_vs_src =
    "#version 450\n"
    "layout(set = 1, binding = 0) uniform U { vec4 z; } u;\n"
    "void main(void) {\n"
    "  vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);\n"
    "  gl_Position = vec4(p * 2.0 - 1.0, u.z.x, 1.0);\n"
    "}\n";
static const char *ddg_clear_fs_src =
    "#version 450\n"
    "layout(set = 3, binding = 0) uniform U { vec4 c; } u;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void) { oCol = u.c; }\n";
static SDL_GPUShader *ddg_clear_vs, *ddg_clear_fs;
static SDL_GPUGraphicsPipeline *ddg_clear_pipes[64];

static SDL_GPUGraphicsPipeline *ddg_clear_pipe(int cmask, int cz, int cs)
{
    int k = (cmask & 15) | (cz ? 16 : 0) | (cs ? 32 : 0);
    SDL_GPUGraphicsPipelineCreateInfo ci;
    SDL_GPUColorTargetDescription target;
    SDL_GPUStencilOpState so;

    if (ddg_clear_pipes[k])
        return ddg_clear_pipes[k];
    if (!ddg_clear_vs) {
        ddg_compile_ubos = 1;
        if (!ddg_compile(SDL_GPU_SHADERSTAGE_VERTEX, ddg_clear_vs_src, 0, &ddg_clear_vs))
            ddg_clear_vs = NULL;
        if (!ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_clear_fs_src, 0, &ddg_clear_fs))
            ddg_clear_fs = NULL;
        ddg_compile_ubos = 0;
    }
    if (!ddg_clear_vs || !ddg_clear_fs)
        return NULL;
    memset(&target, 0, sizeof target);
    target.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    target.blend_state.enable_color_write_mask = true;
    target.blend_state.color_write_mask =
        ((cmask & 1) ? SDL_GPU_COLORCOMPONENT_R : 0) | ((cmask & 2) ? SDL_GPU_COLORCOMPONENT_G : 0) |
        ((cmask & 4) ? SDL_GPU_COLORCOMPONENT_B : 0) | ((cmask & 8) ? SDL_GPU_COLORCOMPONENT_A : 0);
    memset(&so, 0, sizeof so);
    so.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
    so.fail_op = SDL_GPU_STENCILOP_KEEP;
    so.depth_fail_op = SDL_GPU_STENCILOP_KEEP;
    so.pass_op = cs ? SDL_GPU_STENCILOP_REPLACE : SDL_GPU_STENCILOP_KEEP;
    memset(&ci, 0, sizeof ci);
    ci.vertex_shader = ddg_clear_vs;
    ci.fragment_shader = ddg_clear_fs;
    ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    ci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    ci.rasterizer_state.enable_depth_clip = false;
    ci.depth_stencil_state.enable_depth_test = cz ? true : false;
    ci.depth_stencil_state.enable_depth_write = cz ? true : false;
    ci.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
    ci.depth_stencil_state.enable_stencil_test = cs ? true : false;
    ci.depth_stencil_state.front_stencil_state = so;
    ci.depth_stencil_state.back_stencil_state = so;
    ci.depth_stencil_state.compare_mask = 0xFF;
    ci.depth_stencil_state.write_mask = 0xFF;
    ci.target_info.color_target_descriptions = &target;
    ci.target_info.num_color_targets = 1;
    ci.target_info.depth_stencil_format = ddg_depth_fmt;
    ci.target_info.has_depth_stencil_target = true;
    ci.multisample_state.sample_count = ddg_samples;
    ddg_clear_pipes[k] = SDL_CreateGPUGraphicsPipeline(ddg_dev, &ci);
    if (!ddg_clear_pipes[k])
        DDG_LOG("clear pipeline %d failed: %s\n", k, SDL_GetError());
    return ddg_clear_pipes[k];
}

/* The clip rectangle of a batch on the virtual screen: the bounds of where its corners go. With
 * the head tilted the bounds are a little larger than the rectangle. */
static void ddg_move_clip(const Nv2aSurface *s, int *x0, int *y0, int *x1, int *y1)
{
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
    const float size[2] = { (float)s->width, (float)s->height };

    for (int k = 0; k < 4; k++) {
        const float x = (float)(k & 1 ? *x1 : *x0) / size[0] * 2.0f - 1.0f;
        const float y = 1.0f - (float)(k & 2 ? *y1 : *y0) / size[1] * 2.0f;
        float p[3];
        for (int i = 0; i < 3; i++)
            p[i] = ddg_screen[i][0] * x + ddg_screen[i][1] * y + ddg_screen[i][2];
        if (!(p[2] > 1e-3f)) {          /* behind the eye: no useful bounds */
            *x0 = *y0 = 0;
            *x1 = (int)s->width; *y1 = (int)s->height;
            return;
        }
        p[0] = (p[0] / p[2] + 1.0f) * 0.5f * size[0];
        p[1] = (1.0f - p[1] / p[2]) * 0.5f * size[1];
        for (int i = 0; i < 2; i++) {
            lo[i] = fminf(lo[i], p[i]);
            hi[i] = fmaxf(hi[i], p[i]);
        }
    }
    *x0 = (int)floorf(fminf(fmaxf(lo[0], 0.0f), size[0]));
    *y0 = (int)floorf(fminf(fmaxf(lo[1], 0.0f), size[1]));
    *x1 = (int)ceilf(fminf(fmaxf(hi[0], 0.0f), size[0]));
    *y1 = (int)ceilf(fminf(fmaxf(hi[1], 0.0f), size[1]));
}

static void ddg_clear_one(const Nv2aSurface *sc, const Nv2aRenderState *rs,
                          uint32_t flags, uint32_t argb, uint32_t zstencil)
{
    SDL_GPUCommandBuffer *cmd;
    SDL_GPURenderPass *rp;
    uint32_t reach_w, reach_h, pw, w, h, zraw;
    float lo = 0.0f, hi = 1.0f, zc;
    int ccol, cz, cs, partial;
    SDL_FColor cc;

    if (!ddg_active || ddg_failed || !sc || !sc->color_va || sc->bytes_per_pixel != 4
        || !(flags & 0xF3u))
        return;
    reach_w = sc->clip_x + sc->width; reach_h = sc->clip_y + sc->height;
    pw = sc->pitch / 4;
    w = (pw >= reach_w && pw <= 4096) ? pw : reach_w;
    h = reach_h;
    if (!w || !h || !ddg_targets(sc->color_va, w, h))
        return;
    partial = sc->clip_x || sc->clip_y || reach_w < ddg_rt_w || reach_h < ddg_rt_h;
    ccol = (flags & 0xF0u) == 0xF0u;
    cz = (flags & 0x1u) && ddg_depth;
    cs = (flags & 0x2u) && ddg_depth;

    if (rs && rs->depth_max > rs->depth_min && ddg_depth_map) {
        lo = rs->depth_min; hi = rs->depth_max;
    }
    /* Z24S8: depth in the top 24 bits, stencil in the low byte. A 16-bit
     * depth buffer (clip max 0xFFFF) keeps depth in the low 16. */
    zraw = hi <= 65535.5f ? (zstencil & 0xFFFFu) : (zstencil >> 8);
    zc = ((float)zraw - lo) / (hi - lo);
    zc = zc < 0.0f ? 0.0f : (zc > 1.0f ? 1.0f : zc);

    cc.r = ((argb >> 16) & 0xFFu) / 255.0f; cc.g = ((argb >> 8) & 0xFFu) / 255.0f;
    cc.b = (argb & 0xFFu) / 255.0f;         cc.a = ((argb >> 24) & 0xFFu) / 255.0f;
    if (!ccol) {
        uint32_t c0 = ddg_clear_rgba;
        cc.r = ((c0 >> 16) & 0xFFu) / 255.0f; cc.g = ((c0 >> 8) & 0xFFu) / 255.0f;
        cc.b = (c0 & 0xFFu) / 255.0f;         cc.a = ((c0 >> 24) & 0xFFu) / 255.0f;
    }

    if (partial) {
        /* NV097 colour bits: R 0x10, G 0x20, B 0x40, A 0x80. */
        int cmask = (int)((flags >> 4) & 0xFu);
        SDL_GPUGraphicsPipeline *cp;
        float zu[4] = { zc, 0, 0, 0 }, cu[4];
        cz = (flags & 0x1u) && ddg_depth;
        cs = (flags & 0x2u) && ddg_depth;
        if (!ddg_depth || !(cp = ddg_clear_pipe(cmask, cz, cs)))
            return;
        cc.r = ((argb >> 16) & 0xFFu) / 255.0f; cc.g = ((argb >> 8) & 0xFFu) / 255.0f;
        cc.b = (argb & 0xFFu) / 255.0f;         cc.a = ((argb >> 24) & 0xFFu) / 255.0f;
        cu[0] = cc.r; cu[1] = cc.g; cu[2] = cc.b; cu[3] = cc.a;
        cmd = NULL;
        if (!DDG_GATHERS) {
            ddg_ring_slot();
            if (!(cmd = SDL_AcquireGPUCommandBuffer(ddg_dev)))
                return;
        }
        {
            SDL_GPULoadOp ld = (*ddg_open_cur || ddg_rt_persist) ? SDL_GPU_LOADOP_LOAD
                                                                 : SDL_GPU_LOADOP_CLEAR;
            SDL_GPULoadOp dld = *ddg_open_cur ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
            uint32_t x0 = sc->clip_x, y0 = sc->clip_y;
            uint32_t x1 = reach_w < ddg_rt_w ? reach_w : ddg_rt_w;
            uint32_t y1 = reach_h < ddg_rt_h ? reach_h : ddg_rt_h;
            /* An interface window clears the depth behind itself: that goes where the window
             * goes (ddg_part_of_picture's rule). */
            if (dah_vr_stereo() && ddg_rt_w >= 640 && ddg_rt_h >= 480
                && (x0 > 1 || y0 > 1 || x1 + 1 < ddg_rt_w || y1 + 1 < ddg_rt_h)
                && dah_vr_screen((int)ddg_eye, ddg_screen)) {
                Nv2aSurface whole = *sc;
                int r[4] = { (int)x0, (int)y0, (int)x1, (int)y1 };
                whole.width = ddg_rt_w; whole.height = ddg_rt_h;
                ddg_move_clip(&whole, &r[0], &r[1], &r[2], &r[3]);
                x0 = (uint32_t)r[0]; y0 = (uint32_t)r[1]; x1 = (uint32_t)r[2]; y1 = (uint32_t)r[3];
            }
            SDL_GPUColorTargetInfo ct = ddg_color_target(ld, (SDL_FColor){ 0, 0, 0, 0 });
            SDL_GPUDepthStencilTargetInfo dt = { .texture = ddg_depth,
                    .clear_depth = ddg_depth_clear, .load_op = dld,
                    .store_op = SDL_GPU_STOREOP_STORE,
                    .stencil_load_op = dld, .stencil_store_op = SDL_GPU_STOREOP_STORE };
            const SDL_GPUViewport view = {
                .w = (float)(ddg_rt_w * ddg_scale), .h = (float)(ddg_rt_h * ddg_scale),
                .min_depth = 0.0f, .max_depth = 1.0f };
            if (DDG_GATHERS) {
                const int some = x1 > x0 && y1 > y0;
                gather_draw(ddg_dev, (int)ddg_eye, &ct, &dt, &(GatherDraw){
                    .pipeline = some ? cp : NULL, .viewport = view,
                    .scissor = { .x = (int)(x0 * ddg_scale), .y = (int)(y0 * ddg_scale),
                        .w = some ? (int)((x1 - x0) * ddg_scale) : 0,
                        .h = some ? (int)((y1 - y0) * ddg_scale) : 0 },
                    .has_stencil_ref = 1, .stencil_ref = (uint8_t)(zstencil & 0xFFu), .count = 3,
                    .vertex_uniform = zu, .vertex_uniform_size = sizeof zu,
                    .fragment_uniform = cu, .fragment_uniform_size = sizeof cu });
                *ddg_open_cur = 1;
                ddg_n_clear_partial++;
                return;
            }
            rp = SDL_BeginGPURenderPass(cmd, &ct, 1, &dt);
            if (rp) {
                SDL_BindGPUGraphicsPipeline(rp, cp);
                SDL_SetGPUViewport(rp, &view);
                if (x1 > x0 && y1 > y0)
                    SDL_SetGPUScissor(rp, &(SDL_Rect){
                        .x = (int)(x0 * ddg_scale), .y = (int)(y0 * ddg_scale),
                        .w = (int)((x1 - x0) * ddg_scale), .h = (int)((y1 - y0) * ddg_scale) });
                SDL_SetGPUStencilReference(rp, (Uint8)(zstencil & 0xFFu));
                SDL_PushGPUVertexUniformData(cmd, 0, zu, sizeof zu);
                SDL_PushGPUFragmentUniformData(cmd, 0, cu, sizeof cu);
                if (x1 > x0 && y1 > y0)
                    SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
                SDL_EndGPURenderPass(rp);
            }
        }
        ddg_ring[ddg_ring_i].fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        if (!ddg_ring[ddg_ring_i].fence)
            ddg_submit_fail("clear");
        *ddg_open_cur = 1;
        if (ddg_n_clear_partial++ < 4)
            DDG_LOG("partial clear 0x%08X flags=0x%02X rect %u,%u-%u,%u z=%.6f\n",
                    sc->color_va, flags, sc->clip_x, sc->clip_y, reach_w, reach_h, zc);
        return;
    }

    SDL_GPUColorTargetInfo cct = ddg_color_target(
            ccol ? SDL_GPU_LOADOP_CLEAR
                 : (*ddg_open_cur || ddg_rt_persist) ? SDL_GPU_LOADOP_LOAD
                                                     : SDL_GPU_LOADOP_CLEAR, cc);
    SDL_GPUDepthStencilTargetInfo cdt = { .texture = ddg_depth,
            .clear_depth = cz ? zc : ddg_depth_clear,
            .load_op = cz ? SDL_GPU_LOADOP_CLEAR
                     : *ddg_open_cur ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR,
            .store_op = SDL_GPU_STOREOP_STORE,
            .stencil_load_op = cs ? SDL_GPU_LOADOP_CLEAR
                             : *ddg_open_cur ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR,
            .stencil_store_op = SDL_GPU_STOREOP_STORE,
            .clear_stencil = (Uint8)(cs ? (zstencil & 0xFFu) : 0) };
    if (DDG_GATHERS) {
        gather_draw(ddg_dev, (int)ddg_eye, &cct, ddg_depth ? &cdt : NULL, NULL);
        *ddg_open_cur = 1;
        ddg_n_clear++;
        return;
    }
    ddg_ring_slot();
    cmd = SDL_AcquireGPUCommandBuffer(ddg_dev);
    if (!cmd)
        return;
    rp = SDL_BeginGPURenderPass(cmd, &cct, 1, ddg_depth ? &cdt : NULL);
    if (rp)
        SDL_EndGPURenderPass(rp);
    ddg_ring[ddg_ring_i].fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!ddg_ring[ddg_ring_i].fence)
        ddg_submit_fail("clear");
    *ddg_open_cur = 1;
    if (ddg_n_clear++ < 4)
        DDG_LOG("clear 0x%08X flags=0x%02X z=%.6f stencil=%u colour=%d\n",
                sc->color_va, flags, cz ? zc : -1.0f, cs ? (zstencil & 0xFFu) : 0u, ccol);
}

void dah_gpu_draw_clear(const Nv2aSurface *sc, const Nv2aRenderState *rs,
                        uint32_t flags, uint32_t argb, uint32_t zstencil)
{
    ddg_clear_one(sc, rs, flags, argb, zstencil);
    if (!dah_vr_stereo())
        return;
    ddg_eye = 1;
    ddg_clear_one(sc, rs, flags, argb, zstencil);
    ddg_eye = 0;
}

static void ddg_cancel(SDL_GPUCommandBuffer *cmd)
{
    if (cmd)                    /* gathering: it has none of its own */
        SDL_CancelGPUCommandBuffer(cmd);
}

static void ddg_draw_one(const Nv2aSurface *sc, const Nv2aBatch *b)
{
    /* `sc` describes the CLIP rectangle (nv2a_backend.h); vertices are in
     * whole-buffer pixels. Everything below works on `s`, the same surface
     * sized to the whole buffer, and only the scissor uses the clip. Sizing
     * the target from the clip gave every HUD element its own tiny texture
     * that was never presented (docs/gpu-audit.md finding 8). */
    Nv2aSurface buf = *sc;
    const Nv2aSurface *s = &buf;
    SDL_GPUCommandBuffer *cmd;
    SDL_GPURenderPass *rp;
    SDL_GPUGraphicsPipeline *pipe;
    SDL_GPUTexture *tex;
    SDL_FColor cc;
    SDL_FColor blend_cc = { 0, 0, 0, 0 };
    int blend, depth;

    ddg_n_batch++;
    if (b->texture1) ddg_n_t1++;
    if (b->texture2) ddg_n_t2++;
    if (b->texture3) ddg_n_t3++;
    if (ddg_batch_log > 0 && ((ddg_n_batch % (unsigned long long)ddg_batch_every) == 0
                              || ((ddg_batch_of || !ddg_batch_target)
                                  && ddg_batch_target
                                  && s->color_va == ddg_batch_target
                                  && (!ddg_batch_of || (b->texture
                                      && b->texture->offset == ddg_batch_of))))) {
        const Nv2aTexture *t = b->texture;
        DDG_LOG("batch %u verts tex=%s off=0x%08X %ux%u fmt=0x%02X lv=%u filt=0x%08X "
                "t1=%s t2=%s t3=%s blend=%u src=%u dst=%u depth=%u mask=0x%08X "
                "atest=%u afunc=0x%X aref=%u cull=%u face=%u stencil=%u dw=%u dfunc=0x%X\n",
                b->count, t ? "yes" : "no", t ? t->offset : 0u,
                t ? t->width : 0u, t ? t->height : 0u, t ? t->color : 0u,
                t ? t->levels : 0u, t ? t->filter : 0u,
                b->texture1 ? "yes" : "no", b->texture2 ? "yes" : "no",
                b->texture3 ? "yes" : "no",
                b->state ? b->state->blend_enable : 0u,
                b->state ? b->state->blend_src : 0u,
                b->state ? b->state->blend_dst : 0u,
                b->state ? b->state->depth_test_enable : 0u,
                b->state ? b->state->color_mask : 0u,
                b->state ? b->state->alpha_test_enable : 0u,
                b->state ? b->state->alpha_func : 0u,
                b->state ? b->state->alpha_ref : 0u,
                b->state ? b->state->cull_enable : 0u,
                b->state ? b->state->cull_face : 0u,
                b->state ? b->state->stencil_enable : 0u,
                b->state ? b->state->depth_write : 0u,
                b->state ? b->state->depth_func : 0u);
        ddg_batch_log--;
        if (b->state && b->state->stencil_enable)
            DDG_LOG("  stencil func=0x%X ref=%u fmask=0x%02X wmask=0x%02X "
                    "fail=0x%X zfail=0x%X zpass=0x%X\n",
                    b->state->stencil_func, b->state->stencil_ref,
                    b->state->stencil_func_mask, b->state->stencil_write_mask,
                    b->state->stencil_fail, b->state->stencil_zfail,
                    b->state->stencil_zpass);
        if (b->count && b->vertices) {
            float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
            uint32_t vi;
            for (vi = 0; vi < b->count; vi++) {
                const Nv2aVertex *vv = &b->vertices[vi];
                if (vv->x < x0) x0 = vv->x;
                if (vv->x > x1) x1 = vv->x;
                if (vv->y < y0) y0 = vv->y;
                if (vv->y > y1) y1 = vv->y;
            }
            DDG_LOG("  bbox x=%.0f..%.0f y=%.0f..%.0f surf=0x%08X zeta=0x%08X\n",
                    x0, x1, y0, y1, s->color_va, b->state ? b->state->zeta_va : 0u);
        }
        if (b->count && b->vertices)
            DDG_LOG("  v0 diffuse=0x%08X specular=0x%08X fog=0x%08X rhw=%g"
                    " tc0=(%g,%g,%g,%g)\n",
                    b->vertices[0].diffuse, b->vertices[0].specular,
                    b->vertices[0].fog, b->vertices[0].rhw,
                    b->vertices[0].tc[0][0], b->vertices[0].tc[0][1],
                    b->vertices[0].tc[0][2], b->vertices[0].tc[0][3]);
        /* The other stages' identities, not just whether they exist: the Earth
         * renders its continents but not its ocean, which says a stage carrying
         * the ocean colour is arriving empty, and the only way to tell "absent
         * from the batch" from "present but sampling black" is to see what each
         * stage actually points at. */
        {
            const Nv2aTexture *st[3] = { b->texture1, b->texture2, b->texture3 };
            int si;
            for (si = 0; si < 3; si++)
                if (st[si])
                    DDG_LOG("  stage%d off=0x%08X %ux%u pitch=%u fmt=0x%02X\n",
                            si + 1, st[si]->offset, st[si]->width,
                            st[si]->height, st[si]->pitch, st[si]->color);
        }
        /* The combiner, in the same dump as the stages it consumes. The point of
         * collecting this is to find out which programs this title actually
         * emits before writing a translator for them -- the NV2A combiner is
         * eight general stages plus a final, and translating all of it is a
         * project, whereas the handful of programs a given game uses is usually
         * small enough to cover exactly. */
        if (b->rc) {
            const Nv2aCombiner *rc = b->rc;
            int ns = (int)(rc->control & 0xFF), st;
            DDG_LOG("  rc control=0x%08X stages=%d final0=0x%08X final1=0x%08X"
                    " fc0=0x%08X fc1=0x%08X stage_prog=0x%05X\n",
                    rc->control, ns, rc->final0, rc->final1,
                    rc->final_c0, rc->final_c1, rc->stage_program);
            for (st = 0; st < ns && st < 8; st++)
                DDG_LOG("    s%d cicw=0x%08X cocw=0x%08X aicw=0x%08X aocw=0x%08X"
                        " f0=0x%08X f1=0x%08X\n", st,
                        rc->color_icw[st], rc->color_ocw[st],
                        rc->alpha_icw[st], rc->alpha_ocw[st],
                        rc->factor0[st], rc->factor1[st]);
        }
        {
            const Nv2aTexture *st[4] = { b->texture, b->texture1, b->texture2,
                                         b->texture3 };
            int i;
            for (i = 0; i < 4; i++) {
                if (!st[i])
                    continue;
                DDG_LOG("  stage%d off=0x%08X %ux%u pitch=%u fmt=0x%02X "
                        "addr_u=0x%08X addr_v=0x%08X lv=%u\n", i, st[i]->offset,
                        st[i]->width, st[i]->height, st[i]->pitch, st[i]->color,
                        st[i]->addr_u, st[i]->addr_v, st[i]->levels);
            }
        }
    }
    if (!ddg_active || ddg_failed || !b->count || !s->width || !s->height) {
        static int r0 = 0;
        if (!r0) { r0 = 1;
            DDG_LOG("exit 0: active=%d failed=%d count=%u w=%u h=%u\n", ddg_active,
                    ddg_failed, b->count, s->width, s->height); }
        return;
    }
    {
        /* Buffer width from the pitch when it is plausible, else as far as the
         * clip reaches; height as far as the clip reaches (ddg_targets keeps
         * the largest seen for the address). */
        uint32_t reach_w = sc->clip_x + sc->width, reach_h = sc->clip_y + sc->height;
        uint32_t pw = sc->bytes_per_pixel ? sc->pitch / sc->bytes_per_pixel : 0;
        buf.width  = (pw >= reach_w && pw <= 4096) ? pw : reach_w;
        buf.height = reach_h;
    }
    /* Stencil written as colour. The farm marks its shadows by drawing into its
     * own depth/stencil buffer AS A COLOUR SURFACE (colour va == zeta va),
     * blue channel only and additive: in Z24S8 memory the blue byte is the
     * stencil, so the marks raise the stencil above the cleared 128, and a
     * full-screen overlay then darkens wherever stencil != 128. Our colour
     * targets and depth/stencil textures are separate, so here the batch is
     * redirected to the colour target that last used this zeta buffer -- its
     * depth/stencil texture is the one the overlay will test -- with colour
     * writes off and the blue write turned into a stencil write. */
    ddg_zalias = 0;
    if (b->state && b->state->zeta_va) {
        uint32_t zva = b->state->zeta_va;
        int zi;
        if (s->color_va != zva) {
            for (zi = 0; zi < 4 && ddg_zown[zi].zeta && ddg_zown[zi].zeta != zva; zi++)
                ;
            if (zi == 4)
                zi = 3;
            ddg_zown[zi].zeta = zva;
            ddg_zown[zi].color = s->color_va;
        } else if (ddg_stencil_on && b->state->color_mask == 0x00000001u) {
            for (zi = 0; zi < 4 && ddg_zown[zi].zeta != zva; zi++)
                ;
            if (zi == 4 || !ddg_zown[zi].color)
                return;         /* nothing has used this depth buffer yet */
            if (ddg_zalias_on < 0) {
                /* Off by default since 12-05: the redirect made every shadow
                 * volume face a full 255 mark, so long dark bands ran from
                 * every fence post where xemu (which keeps colour and
                 * depth/stencil apart) shows none. DAH_GPU_ZALIAS=1 restores. */
                const char *e = getenv("DAH_GPU_ZALIAS");
                ddg_zalias_on = e && e[0] == '1';
            }
            if (!ddg_zalias_on) {
                if (ddg_prog)
                    ddg_prog_refused = 1;   /* CPU route then skips it here too */
                return;
            }
            if (ddg_prog) {     /* takes its stencil value from vertex 0's colour */
                ddg_prog_refused = 1;
                return;
            }
            buf.color_va = ddg_zown[zi].color;
            ddg_zalias = 1;
            ddg_n_zalias++;
            if (getenv("DAH_GPU_ZALIAS_LOG") && ddg_n_zalias < 400)
                DDG_LOG("zalias #%lu: n=%u blend en=%u src=%X dst=%X eq=%X cull en=%u face=%X front=%X"
                        " v0=%08X depth func=%X\n", ddg_n_zalias, b->count,
                        b->state->blend_enable, b->state->blend_src, b->state->blend_dst,
                        b->state->blend_eq, b->state->cull_enable, b->state->cull_face,
                        b->state->front_face, b->count ? b->vertices[0].diffuse : 0,
                        b->state->depth_func);
        }
    }
    if (!ddg_targets(s->color_va, s->width, s->height)) {
        static int r1 = 0;
        if (!r1) { r1 = 1; DDG_LOG("exit 1: ddg_targets(0x%08X,%u,%u) failed\n",
                                   s->color_va, s->width, s->height); }
        return;                 /* skip this batch; do NOT latch the path off */
    }
    buf.width = ddg_rt_w; buf.height = ddg_rt_h;   /* the target as it really is */

    /* Take this batch's upload slot before anything is staged into it. Blocks
     * only if the GPU has not finished with the slot DDG_RING batches ago. */
    cmd = NULL;
    if (!DDG_GATHERS) {
        ddg_ring_slot();
        cmd = SDL_AcquireGPUCommandBuffer(ddg_dev);
        if (!cmd) return;
    }

    /* Acquired before the texture lookup so the upload is recorded on this same
     * command buffer, and so on the same queue as the pass that samples it. */
    /* Every stage the batch carries, not just stage 0. A stage the cache cannot
     * serve stops the chain: sampling stage 0 with a missing stage 1 is the
     * single-stage picture this used to draw, which is worse than untextured. */
    SDL_GPUTexture *texs[4];
    DdgTex *slots[4];
    int ntex = 0;
    int stage0_is_target = 0;
    ddg_sampled_target = 0;
    if (!ddg_skip_tex) {
        const Nv2aTexture *stages[4] = { b->texture, b->texture1, b->texture2,
                                         b->texture3 };
        for (int i = 0; i < 4; i++)
            ddg_stage_tex[i] = stages[i];
        if (ddg_only_tex && (!b->texture || b->texture->offset != ddg_only_tex))
            return;
        if (ddg_hide_tex && b->texture && b->texture->offset == ddg_hide_tex)
            return;
        for (int i = 0; i < 4; i++) {
            SDL_GPUTexture *g;
            if (!stages[i])
                break;
            g = ddg_texture(stages[i], cmd);
            if (!g)
                break;
            slots[ntex] = ddg_tex_hit;
            texs[ntex++] = g;
            if (i == 0)
                stage0_is_target = ddg_sampled_target;      /* later stages stay bound unused */
        }
    }
    ddg_sampled_target = stage0_is_target;
    tex = ntex ? texs[0] : NULL;
    /* Does a second binding poison the whole fragment-sampler set write, or is
     * it the second texture itself? Duplicating stage 0 into every slot keeps
     * the binding count and the pipeline identical while making every bound
     * texture one we know is good. */
    if (ddg_tex_dup && ntex > 1)
        for (int i = 1; i < ntex; i++)
            texs[i] = texs[0];
    /* Batches that carry more than one stage are combiner passes -- detail,
     * lightmap and mask passes whose stage maps sample black on their own and
     * whose colour only appears once the combiner program is applied. Until
     * the combiner is modelled, drawing them paints a flat black quad over the
     * scene the single-stage batches got right, which is strictly worse than
     * leaving them out. */
    if (ddg_skip_multi && ntex > 1) {
        ddg_cancel(cmd);
        return;
    }
    /* Bisect knob: cap the stages actually sampled, to separate "the
     * multi-sampler pipeline does not draw" from "the combine is wrong". */
    if (ntex > ddg_max_tex)
        ntex = ddg_max_tex;
    blend = ddg_no_blend ? 0 : (ddg_blend_state ? ddg_blend_index(b->state) : 0);
    if (blend < 0)
        blend = 0;          /* factors SDL cannot express: draw unblended */
    if (!ddg_blend_state && b->state && b->state->blend_enable)
        blend = 1;          /* the historical SRC_ALPHA / ONE_MINUS_SRC_ALPHA */
    if (b->state && blend > 0 && ddg_blend[blend].uses_const) {
        /* Only for states that actually name CONSTANT_COLOR: vkCmdSetBlendConstants
         * is dynamic state the pipeline only declares when it needs it, and
         * setting it otherwise is undefined -- on this driver it painted the
         * whole scene black. */
        blend_cc = (SDL_FColor){ ((b->state->blend_color >> 16) & 0xFFu) / 255.0f,
                                 ((b->state->blend_color >> 8) & 0xFFu) / 255.0f,
                                 (b->state->blend_color & 0xFFu) / 255.0f,
                                 ((b->state->blend_color >> 24) & 0xFFu) / 255.0f };
    }
    depth = b->state && b->state->depth_test_enable && !ddg_no_depth;
    ddg_depth_func = (b->state && b->state->depth_func) ? b->state->depth_func : 0x203;
    ddg_color_mask = b->state ? b->state->color_mask : 0x01010101u;
    if (b->state) {
        ddg_cull_enable = b->state->cull_enable;
        (void)0;
        ddg_cull_face   = b->state->cull_face;
        /* 2 forces clockwise, which is the hypothesis under test: if honouring
         * cull_enable culls the geometry that should be visible, the winding
         * arriving from the toolkit is the reverse of what SDL takes as front. */
        ddg_front_ccw   = ddg_face_on == 2 ? 0
            : ddg_face_on ? (b->state->front_face ? b->state->front_face == 0x0901u : 1) : 1;
        ddg_depth_write = b->state->depth_write;
        ddg_st_en    = ddg_stencil_on && b->state->stencil_enable;
        ddg_st_func  = b->state->stencil_func ? b->state->stencil_func : 0x207;
        ddg_st_ref   = b->state->stencil_ref & 0xFFu;
        ddg_st_fmask = b->state->stencil_func_mask & 0xFFu;
        ddg_st_wmask = b->state->stencil_write_mask & 0xFFu;
        ddg_st_fail  = b->state->stencil_fail;
        ddg_st_zfail = b->state->stencil_zfail;
        ddg_st_zpass = b->state->stencil_zpass;
        ddg_atest_enable = b->state->alpha_test_enable;
        ddg_atest_func   = b->state->alpha_func ? b->state->alpha_func : 0x207;
        ddg_atest_ref    = b->state->alpha_ref & 0xFFu;
        if (ddg_force_func) ddg_atest_func = ddg_force_func;
        if (ddg_force_ref || ddg_force_func) ddg_atest_ref = ddg_force_ref & 0xFFu;
        ddg_atest_enable = ddg_atest_enable || ddg_force_func;
    }
    if (ddg_zalias) {
        /* Additive (ONE/ONE) of a lit fragment saturates the byte: 255. With
         * blending off the byte becomes the fragment's blue, taken from the
         * first vertex -- exact for the flat-coloured marks this title draws. */
        int additive = b->state && b->state->blend_enable
                       && b->state->blend_src == 1 && b->state->blend_dst == 1;
        ddg_color_mask = 0;
        ddg_depth_write = 0;
        ddg_st_en = 1;
        ddg_st_func = 0x207;
        ddg_st_ref = additive ? 0xFFu : (b->vertices[0].diffuse & 0xFFu);
        ddg_st_fmask = 0xFF;
        ddg_st_wmask = 0xFF;
        ddg_st_fail = ddg_st_zfail = 0x1E00;
        ddg_st_zpass = 0x1E01;
    }
    pipe = ddg_pipeline(ntex, blend, depth, b->rc);
    if (!pipe) {
        static int r2 = 0;
        if (!r2) { r2 = 1; DDG_LOG("exit 2: pipeline(textured=%d) failed\n", tex != NULL); }
        ddg_cancel(cmd);
        ddg_failed = 1; return;
    }

    if (ddg_prog ? !ddg_prog_upload(cmd, ddg_prog, s, b->texture)
                 : !ddg_vertices(cmd, b, s, b->texture)) {
        static int r3 = 0;
        if (!r3) { r3 = 1; DDG_LOG("exit 3: ddg_vertices(%u verts) failed\n", b->count); }
        ddg_cancel(cmd); return;
    }

    cc.r = ((ddg_clear_rgba >> 16) & 0xFFu) / 255.0f;
    cc.g = ((ddg_clear_rgba >> 8) & 0xFFu) / 255.0f;
    cc.b = (ddg_clear_rgba & 0xFFu) / 255.0f;
    cc.a = ((ddg_clear_rgba >> 24) & 0xFFu) / 255.0f;
    if (ddg_force_clear_set) {
        cc.r = ((ddg_force_clear >> 16) & 0xFFu) / 255.0f;
        cc.g = ((ddg_force_clear >> 8) & 0xFFu) / 255.0f;
        cc.b = (ddg_force_clear & 0xFFu) / 255.0f;
        cc.a = ((ddg_force_clear >> 24) & 0xFFu) / 255.0f;
    }

    /* A forced clear per frame is our choice, not the title's. The title blits
     * the front buffer early in a frame and expects the PREVIOUS frame's pixels
     * there -- which is what guest RAM holds in CPU mode. Clearing on first use
     * each frame hands that blit an empty surface. DAH_GPU_RT_PERSIST keeps the
     * target's contents across frames. */
    SDL_GPUColorTargetInfo dct = ddg_color_target(
        (*ddg_open_cur || ddg_rt_persist) ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR, cc);
    SDL_GPUDepthStencilTargetInfo ddt = { .texture = ddg_depth, .clear_depth = ddg_depth_clear,
                                          .load_op = (*ddg_open_cur && !ddg_depth_clear_each)
                                                       ? SDL_GPU_LOADOP_LOAD
                                                       : SDL_GPU_LOADOP_CLEAR,
                                          .store_op = SDL_GPU_STOREOP_STORE,
                                          .stencil_load_op = *ddg_open_cur ? SDL_GPU_LOADOP_LOAD
                                                                            : SDL_GPU_LOADOP_CLEAR,
                                          .stencil_store_op = SDL_GPU_STOREOP_STORE };
    const SDL_GPUViewport view = { .w = (float)(s->width * ddg_scale),
                                   .h = (float)(s->height * ddg_scale), .max_depth = 1.0f };
    SDL_Rect clip;
    {
        /* Scissor = the title's clip rectangle, inside the target. */
        int x0 = (int)sc->clip_x, y0 = (int)sc->clip_y;
        int x1 = x0 + (int)sc->width, y1 = y0 + (int)sc->height;
        if (x1 > (int)s->width)  x1 = (int)s->width;
        if (y1 > (int)s->height) y1 = (int)s->height;
        if (ddg_on_screen)
            ddg_move_clip(s, &x0, &y0, &x1, &y1);
        if (x0 > x1) x0 = x1;
        if (y0 > y1) y0 = y1;
        clip = (SDL_Rect){ .x = x0 * (int)ddg_scale, .y = y0 * (int)ddg_scale,
                           .w = (x1 - x0) * (int)ddg_scale, .h = (y1 - y0) * (int)ddg_scale };
    }
    if (DDG_GATHERS) {
        GatherDraw g = {
            .pipeline = ddg_skip_draw || (ddg_skip_additive && b->state && b->state->blend_enable
                                          && b->state->blend_src == 1 && b->state->blend_dst == 1)
                        || (ddg_drop_tex && b->texture && b->texture->offset == ddg_drop_tex)
                        ? NULL : pipe,
            .viewport = view, .scissor = clip, .blend_constants = blend_cc,
            .has_blend_constants = blend > 0 && ddg_blend[blend].uses_const,
            .has_stencil_ref = ddg_st_en != 0, .stencil_ref = (uint8_t)ddg_st_ref,
            .has_vertices = 1, .vertices = ddg_put_v, .indexed = ddg_prog != NULL,
            .indices = ddg_put_i, .count = ddg_prog ? ddg_prog->index_count : b->count,
            .vertex_uniform = ddg_prog ? ddg_push : NULL, .vertex_uniform_size = ddg_push_size,
            .fragment_uniform = ddg_rc_push_on ? &ddg_rc_push : NULL,
            .fragment_uniform_size = sizeof ddg_rc_push };
        if (!ddg_uv_debug && !ddg_tex_flat)
            for (; g.textures < ntex; g.textures++) {
                g.texture[g.textures] = (SDL_GPUTextureSamplerBinding){ .texture = texs[g.textures],
                    .sampler = ddg_sampler_for(ddg_stage_tex[g.textures], 1) };
                if (slots[g.textures])
                    slots[g.textures]->gathered = gather_number();
            }
        gather_draw(ddg_dev, (int)ddg_eye, &dct, ddg_skip_depth ? NULL : &ddt, &g);
        *ddg_open_cur = 1;
        if ((++ddg_n_draws % 500) == 0)
            dah_gpu_draw_stats();
        return;
    }
    /* No depth target: pass no description at all. A description with a
     * NULL texture crashed SDL on the first draw (DAH_GPU_SKIP_DEPTH=1). */
    rp = SDL_BeginGPURenderPass(cmd, &dct, 1, ddg_skip_depth ? NULL : &ddt);

    if (blend > 0 && ddg_blend[blend].uses_const)
        SDL_SetGPUBlendConstants(rp, blend_cc);
    SDL_BindGPUGraphicsPipeline(rp, pipe);
    if (ddg_st_en)
        SDL_SetGPUStencilReference(rp, (Uint8)ddg_st_ref);
    SDL_SetGPUViewport(rp, &view);
    SDL_SetGPUScissor(rp, &clip);
    if (ddg_rc_push_on)
        SDL_PushGPUFragmentUniformData(cmd, 0, &ddg_rc_push, sizeof ddg_rc_push);
    SDL_BindGPUVertexBuffers(rp, 0,
        &(SDL_GPUBufferBinding){ .buffer = ddg_ring[ddg_ring_i].vb, .offset = 0 }, 1);
    if (ddg_prog)
        SDL_BindGPUIndexBuffer(rp, &(SDL_GPUBufferBinding){
                                   .buffer = ddg_pring[ddg_ring_i].ib, .offset = 0 },
                               SDL_GPU_INDEXELEMENTSIZE_32BIT);
    if (!ntex && b->texture) {
        /* A batch that had textures but ended up with none: ddg_texture returned
         * NULL for every stage. These draw untextured and come out bright, which
         * is an artifact, not a result -- and the bind log below only fires when
         * ntex is non-zero, so they were invisible in it. */
        static unsigned long untx;
        untx++;
        if (untx <= 3 || (untx % 20000) == 0)
            DDG_LOG("untextured draw #%lu had t0=%08X count=%u\n",
                    untx, b->texture->offset, b->count);
    }
    if (ntex && !ddg_uv_debug && !ddg_tex_flat) {
        SDL_GPUTextureSamplerBinding sb[4];
        int i;
        for (i = 0; i < ntex; i++) {
            sb[i].texture = texs[i];
            sb[i].sampler = ddg_sampler_for(ddg_stage_tex[i], 1);
            if (i == 0) {
                ddg_draw_t0 = (void *)sb[i].texture;
                ddg_draw_s0 = (void *)sb[i].sampler;
            }
        }
        SDL_BindGPUFragmentSamplers(rp, 0, sb, (Uint32)ntex);
        /* One sampler bound while the shader declares several leaves the rest
         * of the set unbound; the draw is dropped rather than drawing black, so
         * say so -- this is the difference between "nothing happened" and
         * "something happened and it was black". */
        if (ddg_bind_log > 0) {
            DDG_LOG("bind ntex=%d verts=%u\n", ntex, b->count);
            ddg_bind_log--;
        }
    }
    /* Per-batch skip, in a LOCAL: ddg_skip_draw is a global diagnostic latch and
     * assigning to it here would stay set for every later batch in the run -- which
     * is exactly what made DAH_GPU_SKIP_ADDITIVE blank the frame and produced a
     * finding that was really this bug. */
    int skip_this = 0;
    if (ddg_skip_additive && b->state && b->state->blend_enable &&
        b->state->blend_src == 0x1 && b->state->blend_dst == 0x1)
        skip_this = 1;
    /* Drop one named texture by skipping the batches that use it as stage 0.
     * Unlike DAH_GPU_ONLY_TEX this leaves every remaining batch's pipeline
     * untouched -- ONLY_TEX returns a NULL texture, which changes ntex and
     * therefore the compiled program, so it is not "the same draws minus one". */
    if (ddg_drop_tex && b->texture && b->texture->offset == ddg_drop_tex)
        skip_this = 1;
    if (!ddg_skip_draw && !skip_this) {
        /* "It is submitted" and "it is drawn" are different claims, and the whole
         * ocean question rests on the second one. Count the batches that actually
         * reach the draw call for a watched stage-0 address. */
        if (ddg_batch_of && b->texture && b->texture->offset == ddg_batch_of) {
            static unsigned long drawn;
            drawn++;
            if ((drawn % 500) == 0 || drawn < 3)
                DDG_LOG("BATCH_OF drawn=%lu ntex=%d blend=%d depth=%d\n",
                        drawn, ntex, blend, depth);
        }
        ddg_draw_seq++;
        ddg_draw_count = b->count;        ddg_draw_ntex  = (uint32_t)ntex;
        ddg_draw_blend = (uint32_t)blend; ddg_draw_depth = (uint32_t)depth;
        ddg_draw_tex   = b->texture ? b->texture->offset : 0u;
        ddg_draw_w     = s->width;        ddg_draw_h     = s->height;
        ddg_draw_slot  = ddg_ring_i;
        ddg_draw_vb    = ddg_ring[ddg_ring_i].vb_bytes;
        if (!ntex) { ddg_draw_t0 = NULL; ddg_draw_s0 = NULL; }
        if (ddg_prog)
            SDL_DrawGPUIndexedPrimitives(rp, ddg_prog->index_count, 1, 0, 0, 0);
        else
            SDL_DrawGPUPrimitives(rp, b->count, 1, 0, 0);
    }
    SDL_EndGPURenderPass(rp);
    /* Read a chosen target back right after a draw into it, rather than at flip.
     * 0x80606000 takes more draws than either front buffer and reads black at flip;
     * this separates "nothing landed" from "it landed and was cleared or overwritten
     * later". */
    if (ddg_dump_target && s->color_va == ddg_dump_target &&
        (ddg_dump_tgt_n++ % 400) == 0) {
        char tl[32];
        snprintf(tl, sizeof tl, "tgt-%08X", ddg_dump_target);
        ddg_download_ppm(ddg_rt, s->width * ddg_scale, s->height * ddg_scale, 4, tl);
    }
    /* The fence is what makes the ring honest: the slot's buffers may not be
     * written again until this submit is done reading them. */
    ddg_ring[ddg_ring_i].fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!ddg_ring[ddg_ring_i].fence)
        ddg_submit_fail("frame");

    *ddg_open_cur = 1;
    ddg_n_draws++;
    if (ddg_n_draws == 1)
        DDG_LOG("first batch: %u verts, tex=%s, blend=%d, depth=%d, surface %ux%u\n",
                b->count, tex ? "yes" : "no", blend, depth, s->width, s->height);
    if ((ddg_n_draws % 500) == 0)
        dah_gpu_draw_stats();
}

void dah_gpu_draw(const Nv2aSurface *sc, const Nv2aBatch *b)
{
    ddg_batch_id++;
    ddg_draw_one(sc, b);
    if (!dah_vr_stereo() || ddg_prog_refused)
        return;                 /* a refused batch comes back through the CPU route, both eyes then */
    ddg_eye = 1;
    ddg_draw_one(sc, b);
    ddg_eye = 0;
}

/* Blit the frame the GPU drew onto the swapchain image. Returns 1 if it did. */
/* Presenting.
 *
 * The frame is handed back to the CPU as a pixel snapshot rather than blitted
 * from the render target to the swapchain. Presenting straight from the GPU
 * gives the window and the rasteriser two owners of one texture: the executor
 * clears and redraws the target the moment a frame is published, so the window
 * thread's blit can land mid-frame and the screen visibly assembles itself a
 * few triangles at a time. A CPU-side "frame ready" flag cannot fix that, and
 * neither can rotating the target, because the flag says nothing about whether
 * the GPU has run the blit yet.
 *
 * Downloading into the snapshot leaves exactly one owner of the window and
 * reuses the handshake the software rasteriser already gets right. It costs one
 * readback per frame, and it is the same choice the upstream SDL3 renderer
 * documents for the same reason.
 */
static SDL_GPUTransferBuffer *ddg_dtb;
static uint32_t ddg_dtb_size;

/* Download the frame the title is about to present.
 *
 * `va` is the guest address of the front buffer the flip named; the render
 * target for that address is the one that holds the finished frame. Falls back
 * to whatever was drawn most recently if the title names a surface we never
 * drew into. `*buf` is grown as needed; the caller holds the snapshot lock. */

/* ------------------------------------------------ presenting from the GPU
 *
 * The window used to show a CPU copy of the frame: every flip, the executor
 * downloaded the render target and waited for the GPU to drain (a full
 * CPU-GPU sync per frame, holding s_snap_mu), and the window thread uploaded
 * it again. Measured 12-05 after vertex programs moved to the GPU: the game
 * flipped 50 times a second and the window showed 20.
 *
 * Now the executor copies the finished target into one of DDG_PRESENT_N
 * textures on the GPU (dah_gpu_draw_publish, no wait) and the window thread
 * draws the newest one to the swapchain (dah_gpu_draw_present), applying the
 * title's gamma ramp in the shader as gamma_apply_locked did on the CPU. A
 * slot is never written while it is the newest or being drawn; once the
 * window has submitted its draw, queue order keeps a later copy behind it. */
#define DDG_PRESENT_N 3
static SDL_GPUTexture *ddg_ptex[DDG_PRESENT_N];
static uint32_t ddg_pw[DDG_PRESENT_N], ddg_ph[DDG_PRESENT_N];
static int ddg_p_latest = -1, ddg_p_reading = -1;
static float ddg_p_lut[DDG_PRESENT_N][256][4];
static int ddg_p_lut_on[DDG_PRESENT_N];
static int ddg_p_eyes[DDG_PRESENT_N];           /* two pictures side by side, for this pose */
static uint32_t ddg_p_pose[DDG_PRESENT_N];
static unsigned long ddg_p_serial[DDG_PRESENT_N];
/* One presents at a time: the window's thread or the headset's. Held from begin to done. */
static pthread_mutex_t ddg_presenting = PTHREAD_MUTEX_INITIALIZER;
static int ddg_presenting_held;
static pthread_mutex_t ddg_p_mu = PTHREAD_MUTEX_INITIALIZER;
static SDL_GPUShader *ddg_p_vs, *ddg_p_fs;
static SDL_GPUGraphicsPipeline *ddg_p_pipe;
static SDL_GPUTextureFormat ddg_p_fmt = SDL_GPU_TEXTUREFORMAT_INVALID;
static SDL_GPUSampler *ddg_p_samp[2];          /* nearest, linear */

static const char *ddg_p_vs_src =
    "#version 450\n"
    "layout(location = 0) out vec2 vUV;\n"
    "void main() {\n"
    "    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));\n"
    "    vUV = vec2(p.x, 1.0 - p.y);   /* surface rows are stored bottom-up (see ddg_vertices) */\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
static const char *ddg_p_fs_src =
    "#version 450\n"
    "layout(location = 0) in vec2 vUV;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "layout(set = 2, binding = 0) uniform sampler2D t;\n"
    /* on.x: the title's gamma ramp. on.y: FXAA. on.z: CAS sharpening strength
     * (0 = off). Post-processing (docs/graphics-improvement-plan.md, phase 4)
     * works on the frame before the ramp, at the frame's own resolution. */
    "layout(std140, set = 3, binding = 0) uniform G { vec4 lut[256]; vec4 on; };\n"
    "vec3 px(vec2 uv) { return texture(t, uv).rgb; }\n"
    "float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
    /* FXAA, the compact 'console' form (Lottes): blend along the edge
     * direction the local luma gradient gives, and keep the wider blend only
     * when it stays within the neighbourhood's luma range. */
    "vec3 fxaa(vec2 uv, vec2 d) {\n"
    "    vec3 nw = px(uv + vec2(-1.0, -1.0) * d), ne = px(uv + vec2(1.0, -1.0) * d);\n"
    "    vec3 sw = px(uv + vec2(-1.0, 1.0) * d),  se = px(uv + vec2(1.0, 1.0) * d);\n"
    "    vec3 m = px(uv);\n"
    "    float lnw = luma(nw), lne = luma(ne), lsw = luma(sw), lse = luma(se), lm = luma(m);\n"
    "    float lmin = min(lm, min(min(lnw, lne), min(lsw, lse)));\n"
    "    float lmax = max(lm, max(max(lnw, lne), max(lsw, lse)));\n"
    "    vec2 dir = vec2(-((lnw + lne) - (lsw + lse)), (lnw + lsw) - (lne + lse));\n"
    "    float red = max((lnw + lne + lsw + lse) * (0.25 / 8.0), 1.0 / 128.0);\n"
    "    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + red);\n"
    "    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * d;\n"
    "    vec3 a = 0.5 * (px(uv + dir * (1.0 / 3.0 - 0.5)) + px(uv + dir * (2.0 / 3.0 - 0.5)));\n"
    "    vec3 b = a * 0.5 + 0.25 * (px(uv - dir * 0.5) + px(uv + dir * 0.5));\n"
    "    float lb = luma(b);\n"
    "    return (lb < lmin || lb > lmax) ? a : b;\n"
    "}\n"
    /* Contrast-adaptive sharpening (AMD FidelityFX CAS, the plain form):
     * sharpen less where the neighbourhood is already contrasty. */
    "vec3 cas(vec2 uv, vec2 d, vec3 e, float sharp) {\n"
    "    vec3 a = px(uv + vec2(-1.0, -1.0) * d), b = px(uv + vec2(0.0, -1.0) * d);\n"
    "    vec3 c = px(uv + vec2(1.0, -1.0) * d),  dd = px(uv + vec2(-1.0, 0.0) * d);\n"
    "    vec3 f = px(uv + vec2(1.0, 0.0) * d),   g = px(uv + vec2(-1.0, 1.0) * d);\n"
    "    vec3 h = px(uv + vec2(0.0, 1.0) * d),   i = px(uv + vec2(1.0, 1.0) * d);\n"
    "    vec3 mn = min(min(min(dd, e), min(f, b)), h);\n"
    "    vec3 mx = max(max(max(dd, e), max(f, b)), h);\n"
    "    mn += min(mn, min(min(a, c), min(g, i)));\n"
    "    mx += max(mx, max(max(a, c), max(g, i)));\n"
    "    vec3 amp = sqrt(clamp(min(mn, 2.0 - mx) / max(mx, vec3(1e-5)), 0.0, 1.0));\n"
    "    vec3 w = amp * (-1.0 / mix(8.0, 5.0, sharp));\n"
    "    return clamp((b * w + dd * w + f * w + h * w + e) / (1.0 + 4.0 * w), 0.0, 1.0);\n"
    "}\n"
    "void main() {\n"
    "    vec2 d = 1.0 / vec2(textureSize(t, 0));\n"
    "    vec4 c = texture(t, vUV);\n"
    "    if (on.y != 0.0) c.rgb = fxaa(vUV, d);\n"
    "    if (on.z > 0.0) c.rgb = cas(vUV, d, c.rgb, on.z);\n"
    "    if (on.x != 0.0) {\n"
    "        ivec3 i = ivec3(clamp(c.rgb, 0.0, 1.0) * 255.0 + 0.5);\n"
    "        c.rgb = vec3(lut[i.r].r, lut[i.g].g, lut[i.b].b);\n"
    "    }\n"
    "    oCol = vec4(c.rgb, 1.0);\n"
    "}\n";

/* Shape of the picture on screen, as aw:ah (0:0 = stretch to the window).
 * DAH_GPU_ASPECT = "16:9", "4:3", any "W:H", or "fill". Default: 16:9 when the
 * console reports a widescreen TV (RECOMP_VIDEO_WIDESCREEN=1), because the title
 * then renders anamorphic -- a 16:9 view squeezed into its 640x480 frame
 * (sub_000E06F0 stores 4:3 and 16:9) -- and expects the TV to stretch it back.
 * Otherwise the frame's own shape. */
static void ddg_p_aspect(uint32_t w, uint32_t h, uint32_t *aw, uint32_t *ah)
{
    static int done; static uint32_t ew, eh; static int fill;
    if (!done) {
        const char *e = getenv("DAH_GPU_ASPECT"), *ws = getenv("RECOMP_VIDEO_WIDESCREEN");
        unsigned a = 0, b = 0;
        if (e && !strcmp(e, "fill"))
            fill = 1;
        else if (e && sscanf(e, "%u:%u", &a, &b) == 2 && a && b)
            ew = a, eh = b;
        else if (ws && !strcmp(ws, "1"))
            ew = 16, eh = 9;
        SDL_Log("[GPU] picture shape %s", fill ? "fills the window" :
                ew ? (ew == 16 && eh == 9 ? "16:9" : "custom (DAH_GPU_ASPECT)") : "the frame's own");
        done = 1;
    }
    if (fill) { *aw = *ah = 0; return; }
    *aw = ew ? ew : w; *ah = ew ? eh : h;
}

/* Two eyes: both targets for `va` side by side in one texture, left eye left. NULL when either
 * is missing (then the caller shows the one it has). */
static SDL_GPUTexture *ddg_side_by_side(uint32_t va, uint32_t *w, uint32_t *h)
{
    static SDL_GPUTexture *both;
    static uint32_t bw, bh;
    SDL_GPUTexture *eye[2] = { NULL, NULL };
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUCopyPass *cp;
    uint32_t ew = 0, eh = 0;
    int i;

    for (i = 0; i < ddg_rt_n; i++)
        if (ddg_rts[i].rt && (ddg_rts[i].va & ~1u) == va) {
            eye[ddg_rts[i].va & 1u] = ddg_rts[i].rt;
            ew = ddg_rts[i].w; eh = ddg_rts[i].h;
        }
    if (!eye[0] || !eye[1])
        return NULL;
    if (!both || bw != ew || bh != eh) {
        SDL_GPUTextureCreateInfo ti;
        if (both)
            ddg_retire_texture(both);
        memset(&ti, 0, sizeof ti);
        ti.type = SDL_GPU_TEXTURETYPE_2D;
        ti.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ti.width = 2 * ew * ddg_scale; ti.height = eh * ddg_scale;
        ti.layer_count_or_depth = 1; ti.num_levels = 1;
        if (!(both = SDL_CreateGPUTexture(ddg_dev, &ti)))
            return NULL;
        bw = ew; bh = eh;
    }
    if (!(cmd = SDL_AcquireGPUCommandBuffer(ddg_dev)))
        return NULL;
    cp = SDL_BeginGPUCopyPass(cmd);
    for (i = 0; i < 2; i++)
        SDL_CopyGPUTextureToTexture(cp,
            &(SDL_GPUTextureLocation){ .texture = eye[i] },
            &(SDL_GPUTextureLocation){ .texture = both, .x = (Uint32)i * ew * ddg_scale },
            ew * ddg_scale, eh * ddg_scale, 1, false);
    SDL_EndGPUCopyPass(cp);
    if (!SDL_SubmitGPUCommandBuffer(cmd))
        return NULL;
    *w = 2 * ew; *h = eh;
    return both;
}

/* Executor thread, at a flip: copy the target for `va` into a present slot.
 * lut: the title's ramp, 3 x 256 (R, G, B), or NULL for none. */
int dah_gpu_draw_publish(uint32_t va, const uint8_t *lut)
{
    SDL_GPUTexture *src = ddg_rt;
    uint32_t sw = ddg_rt_w, sh = ddg_rt_h;
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUCopyPass *cp;
    int i, k, eyes;
    uint32_t pose;

    if (!ddg_p_vs || !ddg_p_fs)
        return 0;
    eyes = dah_vr_drawn_pose(&pose);
    for (k = 0; k < ddg_rt_n; k++)
        if (ddg_rts[k].va == va && ddg_rts[k].rt) {
            src = ddg_rts[k].rt; sw = ddg_rts[k].w; sh = ddg_rts[k].h;
            break;
        }
    if (dah_vr_drawn_two()) {
        SDL_GPUTexture *both = ddg_side_by_side(va, &sw, &sh);
        if (both) src = both; else eyes = 0;
    }
    if (!src || !sw || !sh)
        return 0;
    sw *= ddg_scale;                    /* the target's real size */
    sh *= ddg_scale;
    pthread_mutex_lock(&ddg_p_mu);
    for (i = 0; i < DDG_PRESENT_N && (i == ddg_p_latest || i == ddg_p_reading); i++)
        ;
    pthread_mutex_unlock(&ddg_p_mu);
    if (i == DDG_PRESENT_N)
        return 0;
    if (!ddg_ptex[i] || ddg_pw[i] != sw || ddg_ph[i] != sh) {
        SDL_GPUTextureCreateInfo ti;
        if (ddg_ptex[i])
            SDL_ReleaseGPUTexture(ddg_dev, ddg_ptex[i]);   /* deferred by SDL */
        memset(&ti, 0, sizeof ti);
        ti.type = SDL_GPU_TEXTURETYPE_2D;
        ti.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ti.width = sw; ti.height = sh;
        ti.layer_count_or_depth = 1; ti.num_levels = 1;
        ddg_ptex[i] = SDL_CreateGPUTexture(ddg_dev, &ti);
        ddg_pw[i] = ddg_ptex[i] ? sw : 0;
        ddg_ph[i] = ddg_ptex[i] ? sh : 0;
        if (!ddg_ptex[i])
            return 0;
    }
    if (!(cmd = SDL_AcquireGPUCommandBuffer(ddg_dev)))
        return 0;
    cp = SDL_BeginGPUCopyPass(cmd);
    SDL_CopyGPUTextureToTexture(cp,
        &(SDL_GPUTextureLocation){ .texture = src },
        &(SDL_GPUTextureLocation){ .texture = ddg_ptex[i] }, sw, sh, 1, false);
    SDL_EndGPUCopyPass(cp);
    if (!SDL_SubmitGPUCommandBuffer(cmd))
        return 0;
    ddg_p_lut_on[i] = lut != NULL;
    if (lut)
        for (k = 0; k < 256; k++) {
            ddg_p_lut[i][k][0] = lut[k] / 255.0f;
            ddg_p_lut[i][k][1] = lut[256 + k] / 255.0f;
            ddg_p_lut[i][k][2] = lut[512 + k] / 255.0f;
            ddg_p_lut[i][k][3] = 1.0f;
        }
    {
        static unsigned long serial;
        ddg_p_serial[i] = ++serial;
    }
    ddg_p_eyes[i] = eyes;
    ddg_p_pose[i] = pose;
    pthread_mutex_lock(&ddg_p_mu);
    ddg_p_latest = i;
    pthread_mutex_unlock(&ddg_p_mu);
    return 1;
}

int dah_gpu_draw_present_ready(void)
{
    int r;
    pthread_mutex_lock(&ddg_p_mu);
    r = ddg_p_latest >= 0;
    pthread_mutex_unlock(&ddg_p_mu);
    return r;
}

/* Post-processing at present: window thread only (the menu runs there too). */
static int ddg_post_read;
static float ddg_post_fx, ddg_post_cas;

void dah_gpu_draw_set_post(int fxaa, float cas)
{
    ddg_post_read = 1;
    ddg_post_fx = fxaa ? 1.0f : 0.0f;
    ddg_post_cas = cas < 0.0f ? 0.0f : cas > 1.0f ? 1.0f : cas;
}

/* The F1 menu's panel (src/dah_settings.c): an RGBA8 image drawn over the
 * frame, centred and scaled by a whole number, blended by its alpha. Window
 * thread only: the menu sets it from the event loop, the present pass draws
 * it. NULL hides it. */
static uint32_t *ddg_ov_px;
static int ddg_ov_w, ddg_ov_h, ddg_ov_dirty;
static SDL_GPUTexture *ddg_ov_tex;
static SDL_GPUTransferBuffer *ddg_ov_tb;
static int ddg_ov_tex_w, ddg_ov_tex_h;
static SDL_GPUShader *ddg_ov_vs, *ddg_ov_fs;
static SDL_GPUGraphicsPipeline *ddg_ov_pipe;
static SDL_GPUTextureFormat ddg_ov_fmt = SDL_GPU_TEXTUREFORMAT_INVALID;

static const char *ddg_ov_vs_src =
    "#version 450\n"
    "layout(location = 0) out vec2 vUV;\n"
    "void main() {\n"
    "    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));\n"
    "    vUV = vec2(p.x, 1.0 - p.y);\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
static const char *ddg_ov_fs_src =
    "#version 450\n"
    "layout(location = 0) in vec2 vUV;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "layout(set = 2, binding = 0) uniform sampler2D t;\n"
    "void main() { oCol = texture(t, vUV); }\n";

void dah_gpu_draw_overlay(const uint32_t *rgba, int w, int h)
{
    if (!rgba || w <= 0 || h <= 0) {
        ddg_ov_w = ddg_ov_h = 0;
        return;
    }
    if (w * h > ddg_ov_w * ddg_ov_h || !ddg_ov_px) {
        uint32_t *n = (uint32_t *)realloc(ddg_ov_px, (size_t)w * h * 4);
        if (!n)
            return;
        ddg_ov_px = n;
    }
    memcpy(ddg_ov_px, rgba, (size_t)w * h * 4);
    ddg_ov_w = w;
    ddg_ov_h = h;
    ddg_ov_dirty = 1;
}

/* Before the present pass: the panel's pixels into its texture. */
static void ddg_ov_upload(SDL_GPUCommandBuffer *cmd, SDL_GPUTextureFormat fmt)
{
    SDL_GPUCopyPass *cp;
    void *map;

    if (!ddg_ov_w)
        return;
    if (!ddg_ov_vs) {
        int ubos = ddg_compile_ubos;
        ddg_compile_ubos = 0;
        if (!ddg_compile(SDL_GPU_SHADERSTAGE_VERTEX, ddg_ov_vs_src, 0, &ddg_ov_vs) ||
            !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_ov_fs_src, 1, &ddg_ov_fs))
            ddg_ov_w = 0;           /* no menu, but the game goes on */
        ddg_compile_ubos = ubos;
        if (!ddg_ov_w)
            return;
    }
    if (!ddg_ov_pipe || ddg_ov_fmt != fmt) {
        SDL_GPUGraphicsPipelineCreateInfo ci;
        SDL_GPUColorTargetDescription td;
        if (ddg_ov_pipe)
            SDL_ReleaseGPUGraphicsPipeline(ddg_dev, ddg_ov_pipe);
        memset(&ci, 0, sizeof ci);
        memset(&td, 0, sizeof td);
        td.format = fmt;
        td.blend_state.enable_blend = true;
        td.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        td.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        td.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        td.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        td.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        td.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        ci.vertex_shader = ddg_ov_vs;
        ci.fragment_shader = ddg_ov_fs;
        ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        ci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        ci.target_info.color_target_descriptions = &td;
        ci.target_info.num_color_targets = 1;
        ddg_ov_pipe = SDL_CreateGPUGraphicsPipeline(ddg_dev, &ci);
        ddg_ov_fmt = ddg_ov_pipe ? fmt : SDL_GPU_TEXTUREFORMAT_INVALID;
        if (!ddg_ov_pipe) {
            DDG_LOG("menu pipeline failed: %s\n", SDL_GetError());
            ddg_ov_w = 0;
            return;
        }
    }
    if (!ddg_ov_dirty && ddg_ov_tex)
        return;
    if (!ddg_ov_tex || ddg_ov_tex_w != ddg_ov_w || ddg_ov_tex_h != ddg_ov_h) {
        SDL_GPUTextureCreateInfo ti;
        SDL_GPUTransferBufferCreateInfo bi;
        if (ddg_ov_tex)
            SDL_ReleaseGPUTexture(ddg_dev, ddg_ov_tex);
        if (ddg_ov_tb)
            SDL_ReleaseGPUTransferBuffer(ddg_dev, ddg_ov_tb);
        memset(&ti, 0, sizeof ti);
        ti.type = SDL_GPU_TEXTURETYPE_2D;
        ti.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ti.width = (Uint32)ddg_ov_w; ti.height = (Uint32)ddg_ov_h;
        ti.layer_count_or_depth = 1; ti.num_levels = 1;
        memset(&bi, 0, sizeof bi);
        bi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        bi.size = (Uint32)(ddg_ov_w * ddg_ov_h * 4);
        ddg_ov_tex = SDL_CreateGPUTexture(ddg_dev, &ti);
        ddg_ov_tb = SDL_CreateGPUTransferBuffer(ddg_dev, &bi);
        if (!ddg_ov_tex || !ddg_ov_tb) {
            DDG_LOG("menu texture failed: %s\n", SDL_GetError());
            ddg_ov_w = 0;
            return;
        }
        ddg_ov_tex_w = ddg_ov_w;
        ddg_ov_tex_h = ddg_ov_h;
    }
    /* cycle: the previous upload may still be in flight */
    if (!(map = SDL_MapGPUTransferBuffer(ddg_dev, ddg_ov_tb, true)))
        return;
    memcpy(map, ddg_ov_px, (size_t)ddg_ov_w * ddg_ov_h * 4);
    SDL_UnmapGPUTransferBuffer(ddg_dev, ddg_ov_tb);
    cp = SDL_BeginGPUCopyPass(cmd);
    SDL_UploadToGPUTexture(cp,
        &(SDL_GPUTextureTransferInfo){ .transfer_buffer = ddg_ov_tb },
        &(SDL_GPUTextureRegion){ .texture = ddg_ov_tex, .w = (Uint32)ddg_ov_w,
                                 .h = (Uint32)ddg_ov_h, .d = 1 }, true);
    SDL_EndGPUCopyPass(cp);
    ddg_ov_dirty = 0;
}

/* In the present pass, after the frame: the panel, centred. */
static void ddg_ov_draw(SDL_GPURenderPass *rp, uint32_t dw, uint32_t dh)
{
    uint32_t k, sw, sh;
    if (!ddg_ov_w || !ddg_ov_tex || !ddg_ov_pipe || !ddg_p_samp[0] ||
        ddg_ov_tex_w != ddg_ov_w || ddg_ov_tex_h != ddg_ov_h)
        return;
    /* the largest whole scale that keeps the panel within 80% of the window */
    k = (uint32_t)((dw * 4 / 5) / (uint32_t)ddg_ov_w);
    if ((uint32_t)((dh * 4 / 5) / (uint32_t)ddg_ov_h) < k)
        k = (uint32_t)((dh * 4 / 5) / (uint32_t)ddg_ov_h);
    if (k < 1) k = 1;
    if (k > 4) k = 4;
    sw = (uint32_t)ddg_ov_w * k;
    sh = (uint32_t)ddg_ov_h * k;
    SDL_SetGPUViewport(rp, &(SDL_GPUViewport){
        .x = (float)(((int)dw - (int)sw) / 2), .y = (float)(((int)dh - (int)sh) / 2),
        .w = (float)sw, .h = (float)sh, .min_depth = 0.0f, .max_depth = 1.0f });
    SDL_BindGPUGraphicsPipeline(rp, ddg_ov_pipe);
    SDL_BindGPUFragmentSamplers(rp, 0, &(SDL_GPUTextureSamplerBinding){
        .texture = ddg_ov_tex, .sampler = ddg_p_samp[0] }, 1);
    SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
}

/* 0 or 1: only the left or right one of two pictures (dah_gpu_draw_present_eye). */
static int ddg_p_part = -1;

/* Window thread: draw the newest published frame into the swapchain image,
 * letterboxed to dw x dh. The caller submits `cmd` and then calls
 * dah_gpu_draw_present_done. Returns 0 if nothing was drawn (the pass still
 * cleared the image to black, so the submit is valid either way). */
int dah_gpu_draw_present(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *swap,
                         SDL_GPUTextureFormat fmt, uint32_t dw, uint32_t dh)
{
    static struct { float lut[256][4]; float on[4]; } u;
    SDL_GPURenderPass *rp;
    SDL_GPUColorTargetInfo ct;
    uint32_t w, h, fw = dw, fh = dh;
    int i;

    pthread_mutex_lock(&ddg_p_mu);
    i = ddg_p_reading >= 0 ? ddg_p_reading : ddg_p_latest;     /* held by present_begin */
    ddg_p_reading = i;
    pthread_mutex_unlock(&ddg_p_mu);
    if (i >= 0 && (!ddg_p_pipe || ddg_p_fmt != fmt)) {
        SDL_GPUGraphicsPipelineCreateInfo ci;
        SDL_GPUColorTargetDescription td;
        if (ddg_p_pipe)
            SDL_ReleaseGPUGraphicsPipeline(ddg_dev, ddg_p_pipe);
        memset(&ci, 0, sizeof ci);
        memset(&td, 0, sizeof td);
        td.format = fmt;
        ci.vertex_shader = ddg_p_vs;
        ci.fragment_shader = ddg_p_fs;
        ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        ci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        ci.target_info.color_target_descriptions = &td;
        ci.target_info.num_color_targets = 1;
        ddg_p_pipe = SDL_CreateGPUGraphicsPipeline(ddg_dev, &ci);
        ddg_p_fmt = ddg_p_pipe ? fmt : SDL_GPU_TEXTUREFORMAT_INVALID;
        if (!ddg_p_pipe)
            DDG_LOG("present pipeline failed: %s\n", SDL_GetError());
        if (!ddg_p_samp[0]) {
            SDL_GPUSamplerCreateInfo si;
            memset(&si, 0, sizeof si);
            si.address_mode_u = si.address_mode_v = si.address_mode_w =
                SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            si.min_filter = si.mag_filter = SDL_GPU_FILTER_NEAREST;
            ddg_p_samp[0] = SDL_CreateGPUSampler(ddg_dev, &si);
            si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
            ddg_p_samp[1] = SDL_CreateGPUSampler(ddg_dev, &si);
        }
    }
    if (i >= 0 && ddg_p_pipe && ddg_p_samp[0] && ddg_p_samp[1]) {
        memcpy(u.lut, ddg_p_lut[i], sizeof u.lut);
        u.on[0] = ddg_p_lut_on[i] ? 1.0f : 0.0f;
        {
            /* DAH_GPU_FXAA=1, DAH_GPU_CAS=0..1 (sharpening strength). Off by
             * default; the F1 menu changes them (dah_gpu_draw_set_post). */
            if (!ddg_post_read) {
                const char *e = getenv("DAH_GPU_FXAA"), *c = getenv("DAH_GPU_CAS");
                ddg_post_read = 1;
                dah_gpu_draw_set_post(e && e[0] && e[0] != '0', c && c[0] ? (float)atof(c) : 0.0f);
            }
            u.on[1] = ddg_post_fx;
            u.on[2] = ddg_post_cas;
        }
        SDL_PushGPUFragmentUniformData(cmd, 0, &u, sizeof u);
    } else
        i = -1;
    ddg_ov_upload(cmd, fmt);
    memset(&ct, 0, sizeof ct);
    ct.texture = swap;
    ct.load_op = SDL_GPU_LOADOP_CLEAR;
    ct.store_op = SDL_GPU_STOREOP_STORE;
    ct.clear_color = (SDL_FColor){ 0, 0, 0, 1 };
    rp = SDL_BeginGPURenderPass(cmd, &ct, 1, NULL);
    if (rp && i >= 0) {
        uint32_t aw, ah;
        w = ddg_pw[i]; h = ddg_ph[i];
        ddg_p_aspect(w, h, &aw, &ah);
        if (dah_vr_stereo() && w >= 2 * h)
            aw = w == aw ? aw : 2 * aw;     /* two pictures, each of the shape asked for */
        if (ddg_p_part >= 0)
            fw = 2 * dw;        /* one eye's half fills the target */
        else if (aw && ah) {         /* 0:0 = fill the whole window */
            if ((uint64_t)dw * ah > (uint64_t)dh * aw)
                fw = (uint32_t)((uint64_t)dh * aw / ah);
            else
                fh = (uint32_t)((uint64_t)dw * ah / aw);
        }
        SDL_SetGPUViewport(rp, &(SDL_GPUViewport){
            .x = ddg_p_part >= 0 ? -(float)dw * (float)ddg_p_part : (float)((dw - fw) / 2), .y = (float)((dh - fh) / 2),
            .w = (float)fw, .h = (float)fh, .min_depth = 0.0f, .max_depth = 1.0f });
        SDL_BindGPUGraphicsPipeline(rp, ddg_p_pipe);
        SDL_BindGPUFragmentSamplers(rp, 0, &(SDL_GPUTextureSamplerBinding){
            .texture = ddg_ptex[i],
            .sampler = ddg_p_samp[(fw == w && fh == h) ? 0 : 1] }, 1);
        SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
    }
    if (rp) {
        if (ddg_p_part < 0)     /* the menu would be at two places for two eyes */
            ddg_ov_draw(rp, dw, dh);
        SDL_EndGPURenderPass(rp);
    }
    return i >= 0;
}

/* The menu alone, on nothing, for a panel in front of the two eyes. 0: it is closed. */
int dah_gpu_draw_present_menu(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target,
                              SDL_GPUTextureFormat fmt, uint32_t w, uint32_t h)
{
    SDL_GPURenderPass *rp;

    if (!ddg_ov_w)
        return 0;
    ddg_ov_upload(cmd, fmt);
    rp = SDL_BeginGPURenderPass(cmd, &(SDL_GPUColorTargetInfo){ .texture = target,
        .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE }, 1, NULL);
    if (!rp)
        return 0;
    ddg_ov_draw(rp, w, h);
    SDL_EndGPURenderPass(rp);
    return 1;
}

int dah_gpu_draw_present_eye(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target,
                             SDL_GPUTextureFormat fmt, uint32_t w, uint32_t h, int eye)
{
    int r;
    ddg_p_part = eye;
    r = dah_gpu_draw_present(cmd, target, fmt, w, h);
    ddg_p_part = -1;
    return r;
}

int dah_gpu_draw_present_begin(DahPresentInfo *info)
{
    int i;
    pthread_mutex_lock(&ddg_presenting);
    ddg_presenting_held = 1;
    pthread_mutex_lock(&ddg_p_mu);
    i = ddg_p_reading = ddg_p_latest;
    pthread_mutex_unlock(&ddg_p_mu);
    memset(info, 0, sizeof *info);
    if (i < 0)
        return 0;
    info->serial = ddg_p_serial[i];
    info->eyes = ddg_p_eyes[i];
    info->pose_id = ddg_p_pose[i];
    info->w = ddg_p_eyes[i] ? ddg_pw[i] / 2 : ddg_pw[i];
    info->h = ddg_ph[i];
    return 1;
}

void dah_gpu_draw_present_done(void)
{
    pthread_mutex_lock(&ddg_p_mu);
    ddg_p_reading = -1;
    pthread_mutex_unlock(&ddg_p_mu);
    if (ddg_presenting_held) {
        ddg_presenting_held = 0;
        pthread_mutex_unlock(&ddg_presenting);
    }
}

int dah_gpu_draw_download(uint32_t va, uint8_t **buf, size_t *cap,
                          uint32_t *out_w, uint32_t *out_h)
{
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUCopyPass *cp;
    SDL_GPUTransferBufferCreateInfo tbi;
    SDL_GPUTextureRegion reg;
    SDL_GPUTextureTransferInfo tr;
    SDL_GPUFence *f;
    const uint8_t *px;
    SDL_GPUTexture *src = ddg_rt;
    uint32_t sw = ddg_rt_w, sh = ddg_rt_h, gw, gh;
    size_t need;

    for (int i = 0; i < ddg_rt_n; i++)
        if (ddg_rts[i].va == va && ddg_rts[i].rt) {
            src = ddg_rts[i].rt; sw = ddg_rts[i].w; sh = ddg_rts[i].h;
            break;
        }
    if (dah_vr_drawn_two()) {
        SDL_GPUTexture *both = ddg_side_by_side(va, &sw, &sh);
        if (both) src = both;
    }
    if (!src || !sw || !sh)
        return 0;
    {
        /* The caller gets the guest's size; the target is ddg_scale times it. */
        size_t gneed = (size_t)sw * sh * 4;
        if (*cap < gneed) {
            uint8_t *b = (uint8_t *)realloc(*buf, gneed);
            if (!b) return 0;
            *buf = b; *cap = gneed;
        }
        gw = sw; gh = sh;
        sw *= ddg_scale; sh *= ddg_scale;
    }
    need = (size_t)sw * sh * 4;
    if (ddg_scale == 1 && *cap < need) {
        uint8_t *b = (uint8_t *)realloc(*buf, need);
        if (!b) return 0;
        *buf = b; *cap = need;
    }
    if (ddg_dtb_size < need) {
        if (ddg_dtb) SDL_ReleaseGPUTransferBuffer(ddg_dev, ddg_dtb);
        memset(&tbi, 0, sizeof tbi);
        tbi.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        tbi.size = (Uint32)need;
        ddg_dtb = SDL_CreateGPUTransferBuffer(ddg_dev, &tbi);
        ddg_dtb_size = ddg_dtb ? (uint32_t)need : 0;
        if (!ddg_dtb)
            return 0;
    }

    cmd = SDL_AcquireGPUCommandBuffer(ddg_dev);
    if (!cmd)
        return 0;
    memset(&reg, 0, sizeof reg);
    reg.texture = src; reg.w = sw; reg.h = sh; reg.d = 1;
    memset(&tr, 0, sizeof tr);
    tr.transfer_buffer = ddg_dtb; tr.pixels_per_row = sw;
    cp = SDL_BeginGPUCopyPass(cmd);
    SDL_DownloadFromGPUTexture(cp, &reg, &tr);
    SDL_EndGPUCopyPass(cp);
    f = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!f)
        return 0;
    /* Waits on our own submit, which the unified queue orders after every batch
     * of the frame. Not SDL_WaitForGPUIdle: that also waits on swapchain images
     * the window thread holds, and the two threads deadlock. Fourth argument to
     * SDL_WaitForGPUFences is the fence COUNT, not a timeout. */
    if (!SDL_WaitForGPUFences(ddg_dev, true, &f, 1)) {
        SDL_ReleaseGPUFence(ddg_dev, f);
        return 0;
    }
    SDL_ReleaseGPUFence(ddg_dev, f);
    px = (const uint8_t *)SDL_MapGPUTransferBuffer(ddg_dev, ddg_dtb, false);
    if (!px)
        return 0;
    if (ddg_scale == 1) {
        memcpy(*buf, px, need);
    } else {
        /* Exact box average of each scale x scale block: what the guest would
         * have drawn at its own size, as nearly as one picture can say. */
        uint32_t S = ddg_scale, x, y, c, i, j;
        for (y = 0; y < gh; y++)
            for (x = 0; x < gw; x++)
                for (c = 0; c < 4; c++) {
                    uint32_t sum = 0;
                    for (j = 0; j < S; j++)
                        for (i = 0; i < S; i++)
                            sum += px[(((size_t)(y * S + j) * sw) + x * S + i) * 4 + c];
                    (*buf)[((size_t)y * gw + x) * 4 + c] = (uint8_t)((sum + S * S / 2) / (S * S));
                }
    }
    SDL_UnmapGPUTransferBuffer(ddg_dev, ddg_dtb);
    *out_w = gw; *out_h = gh;
    return 1;
}

void dah_gpu_draw_consume(void)
{
    ddg_frame_ready = 0;
}

void dah_gpu_draw_stats(void)
{
    static unsigned vr_calls;
    if ((vr_calls++ & 255u) == 0)
        dah_vr_stats();
        gather_stats();
    DDG_LOG("clears: %lu whole-target, %lu clip-rectangle\n", ddg_n_clear, ddg_n_clear_partial);
    /* Which surfaces we actually rasterise into. The Earth batches produce no
     * pixels in the front buffer, and the obvious explanation is that they draw
     * into an offscreen surface that is then composited -- if so, the surface
     * address shows up here and the composite is what reads stale guest memory. */
    {
        char list[512];
        size_t used = 0;
        int i;
        list[0] = 0;
        for (i = 0; i < ddg_rt_n && used < sizeof list - 48; i++)
            used += (size_t)snprintf(list + used, sizeof list - used, " 0x%08X:%ux%u(#%lu)",
                                     ddg_rts[i].va, ddg_rts[i].w, ddg_rts[i].h,
                                     ddg_rts[i].draws);
        if (ddg_stat) DDG_LOG("render targets:%s\n", list);
    }
    if (!ddg_stat) return;
    DDG_LOG("%llu draws, %llu verts, %llu textures uploaded, %llu texture skips, "
            "%llu batches rejected to the CPU rasteriser, %ux%u target\n"
            "      surface feedback: %llu texture binds served from a render target\n"
            "      stages: %llu batches, %llu with t1, %llu with t2, %llu with t3\n",
            (unsigned long long)ddg_n_draws, (unsigned long long)ddg_n_verts,
            (unsigned long long)ddg_n_tex, (unsigned long long)ddg_n_tex_skip,
            (unsigned long long)ddg_n_reject,
            ddg_rt_w, ddg_rt_h,
            (unsigned long long)ddg_n_feedback,
            ddg_n_batch, ddg_n_t1, ddg_n_t2, ddg_n_t3);
    {
        char list[512];
        size_t used = 0;
        int f;
        list[0] = 0;
        for (f = 0; f < 256 && used < sizeof list - 32; f++)
            if (ddg_skip_fmt[f])
                used += (size_t)snprintf(list + used, sizeof list - used,
                                         " 0x%02X:%llu", f,
                                         (unsigned long long)ddg_skip_fmt[f]);
        if (used)
            DDG_LOG("      texture skips by format:%s\n", list);
    }
    if (ddg_n_zalias)
        DDG_LOG("      stencil-as-colour batches redirected: %lu\n", ddg_n_zalias);
}
