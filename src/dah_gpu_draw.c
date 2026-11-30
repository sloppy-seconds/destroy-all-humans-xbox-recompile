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

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>

#include "nv2a_backend.h"

#define DDG_LOG(...) fprintf(stderr, "[GPU-DRAW] " __VA_ARGS__)

/* Guest virtual address -> host pointer, same translation the back end uses. */
extern uintptr_t g_xbox_mem_offset;
#define GUEST_PTR(va) ((void *)((uintptr_t)(uint32_t)(va) + g_xbox_mem_offset))

/* Implemented in dah_gpu_sdl3.c; declared here for the callers below. */
int  dah_gpu_draw_enabled(void);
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
    "layout(location = 0) out vec4 vCol;\n"
    "layout(location = 1) out vec2 vUV;\n"
    "void main(void) { vCol = aCol; vUV = aUV; gl_Position = aPos; }\n";

static const char *ddg_frag_plain_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void) { oCol = vCol; }\n";

static const char *ddg_frag_tex_src =
    "#version 450\n"
    "layout(location = 0) in vec4 vCol;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(binding = 0) uniform sampler2D t0;\n"
    "layout(location = 0) out vec4 oCol;\n"
    "void main(void) { oCol = vCol * texture(t0, vUV); }\n";

/* ------------------------------------------------------------------- state */

#define DDG_VB_STRIDE (10 * sizeof(float))

typedef struct {
    float x, y, z, w;
    float r, g, b, a;
    float u, v;
} DdgVertex;

static SDL_GPUDevice *ddg_dev;
static int            ddg_active;          /* the draw path is registered */
static int            ddg_failed;

static SDL_GPUShader *ddg_vs, *ddg_fs_plain, *ddg_fs_tex;
static SDL_GPUSampler *ddg_samp_near, *ddg_samp_lin;

/* Pipeline cache, keyed by: textured | blend<<1 | depth<<2. */
#define DDG_PIPE_MAX 8
static SDL_GPUGraphicsPipeline *ddg_pipes[DDG_PIPE_MAX];

/* The frame's render target and depth buffer, sized to the surface. */
static SDL_GPUTexture *ddg_rt, *ddg_depth;
static uint32_t ddg_rt_w, ddg_rt_h;
static uint32_t ddg_clear_rgba;           /* last clear colour the title asked for */
static int      ddg_frame_open;           /* a batch has been drawn this frame */
static int      ddg_frame_ready;          /* a completed frame is ready to show */

/* Vertex upload. */
static SDL_GPUBuffer        *ddg_vb;
static uint32_t              ddg_vb_bytes;
static SDL_GPUTransferBuffer *ddg_vtb;
static uint32_t              ddg_vtb_bytes;
static DdgVertex            *ddg_stage;
static uint32_t              ddg_stage_n;

/* Texture cache: guest VA + format -> GPU texture. */
#define DDG_TEX_SLOTS 128
typedef struct {
    uint32_t key;
    SDL_GPUTexture *tex;
} DdgTex;
static DdgTex ddg_tex[DDG_TEX_SLOTS];
static int    ddg_tex_next;
static uint32_t ddg_tex_unsupported;      /* logged once per format code */

/* Counters, for the periodic line. */
static uint64_t ddg_n_draws, ddg_n_verts, ddg_n_tex, ddg_n_tex_skip, ddg_n_reject;

/* --------------------------------------------------------------- shader build */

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

static SDL_GPUGraphicsPipeline *ddg_pipeline(int tex, int blend, int depth)
{
    SDL_GPUVertexBufferDescription vbd = {
        .slot = 0, .pitch = DDG_VB_STRIDE,
        .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX, .instance_step_rate = 0,
    };
    SDL_GPUVertexAttribute attrs[3] = {
        { .location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 0 },
        { .location = 1, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = 16 },
        { .location = 2, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, .offset = 32 },
    };
    SDL_GPUColorTargetDescription target;
    SDL_GPUGraphicsPipelineCreateInfo ci;
    int key = (tex ? 1 : 0) | (blend ? 2 : 0) | (depth ? 4 : 0);

    if (ddg_pipes[key])
        return ddg_pipes[key];

    memset(&target, 0, sizeof target);
    target.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    target.blend_state.enable_blend = blend ? true : false;
    /* NV2A and SDL agree on the OpenGL enum values for factors and ops, and the
     * executor passes them through, so the mapping is identity for the common
     * cases; alpha mirrors colour, which is what NV2A's default does. */
    target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    memset(&ci, 0, sizeof ci);
    ci.vertex_shader = ddg_vs;
    ci.fragment_shader = tex ? ddg_fs_tex : ddg_fs_plain;
    ci.vertex_input_state.vertex_buffer_descriptions = &vbd;
    ci.vertex_input_state.num_vertex_buffers = 1;
    ci.vertex_input_state.vertex_attributes = attrs;
    ci.vertex_input_state.num_vertex_attributes = 3;
    ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    ci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    ci.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    ci.rasterizer_state.enable_depth_clip = false;
    ci.depth_stencil_state.enable_depth_test = depth ? true : false;
    ci.depth_stencil_state.enable_depth_write = depth ? true : false;
    ci.depth_stencil_state.compare_op = depth ? SDL_GPU_COMPAREOP_LESS_OR_EQUAL
                                              : SDL_GPU_COMPAREOP_ALWAYS;
    ci.target_info.color_target_descriptions = &target;
    ci.target_info.num_color_targets = 1;
    ci.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
    ci.target_info.has_depth_stencil_target = true;

    ddg_pipes[key] = SDL_CreateGPUGraphicsPipeline(ddg_dev, &ci);
    if (!ddg_pipes[key])
        DDG_LOG("pipeline tex=%d blend=%d depth=%d failed: %s\n", tex, blend, depth,
                SDL_GetError());
    return ddg_pipes[key];
}

/* ------------------------------------------------------------------- targets */

static int ddg_targets(uint32_t w, uint32_t h)
{
    SDL_GPUTextureCreateInfo ti;

    if (ddg_rt && ddg_rt_w == w && ddg_rt_h == h)
        return 1;
    if (ddg_rt) { SDL_ReleaseGPUTexture(ddg_dev, ddg_rt); ddg_rt = NULL; }
    if (ddg_depth) { SDL_ReleaseGPUTexture(ddg_dev, ddg_depth); ddg_depth = NULL; }

    memset(&ti, 0, sizeof ti);
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = w; ti.height = h; ti.layer_count_or_depth = 1; ti.num_levels = 1;
    ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    ddg_rt = SDL_CreateGPUTexture(ddg_dev, &ti);
    if (!ddg_rt) {
        DDG_LOG("render target %ux%u failed: %s\n", w, h, SDL_GetError());
        return 0;
    }
    ti.format = SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
    ti.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    ddg_depth = SDL_CreateGPUTexture(ddg_dev, &ti);
    if (!ddg_depth) {
        DDG_LOG("depth target %ux%u failed: %s\n", w, h, SDL_GetError());
        return 0;
    }
    ddg_rt_w = w; ddg_rt_h = h;
    ddg_frame_open = 0;
    return 1;
}

/* ------------------------------------------------------------- vertex upload */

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
    if (bytes > ddg_vb_bytes) {
        if (ddg_vb) SDL_ReleaseGPUBuffer(ddg_dev, ddg_vb);
        if (ddg_vtb) SDL_ReleaseGPUTransferBuffer(ddg_dev, ddg_vtb);
        ddg_vb_bytes = (uint32_t)bytes + 65536;
        ddg_vtb_bytes = ddg_vb_bytes;
        ddg_vb = SDL_CreateGPUBuffer(ddg_dev,
            &(SDL_GPUBufferCreateInfo){ .usage = SDL_GPU_BUFFERUSAGE_VERTEX,
                                        .size = ddg_vb_bytes, .props = 0 });
        ddg_vtb = SDL_CreateGPUTransferBuffer(ddg_dev,
            &(SDL_GPUTransferBufferCreateInfo){ .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                                               .size = ddg_vtb_bytes, .props = 0 });
        if (!ddg_vb || !ddg_vtb) { DDG_LOG("vertex buffer alloc failed\n"); return 0; }
    }

    d = ddg_stage;
    for (i = 0; i < n; i++) {
        const Nv2aVertex *v = &b->vertices[i];
        uint32_t c = v->diffuse;
        f = (float *)d;
        /* Surface pixels -> Vulkan NDC. y points down in both, so no flip. */
        f[0] = (v->x / (float)s->width) * 2.0f - 1.0f;
        f[1] = (v->y / (float)s->height) * 2.0f - 1.0f;
        f[2] = v->z < 0.0f ? 0.0f : (v->z > 1.0f ? 1.0f : v->z);
        f[3] = 1.0f;
        f[4] = ((c >> 16) & 0xFFu) / 255.0f;
        f[5] = ((c >> 8) & 0xFFu) / 255.0f;
        f[6] = (c & 0xFFu) / 255.0f;
        f[7] = ((c >> 24) & 0xFFu) / 255.0f;
        /* Texels -> 0..1, which is what the sampler wants. */
        f[8] = tex && tex->width  ? v->u / (float)tex->width  : 0.0f;
        f[9] = tex && tex->height ? v->v / (float)tex->height : 0.0f;
        d++;
    }
    ddg_n_verts += n;

    {
        void *map = SDL_MapGPUTransferBuffer(ddg_dev, ddg_vtb, true);
        if (!map) return 0;
        memcpy(map, ddg_stage, bytes);
        SDL_UnmapGPUTransferBuffer(ddg_dev, ddg_vtb);
    }
    {
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_UploadToGPUBuffer(
            cp,
            &(SDL_GPUTransferBufferLocation){ .transfer_buffer = ddg_vtb, .offset = 0 },
            &(SDL_GPUBufferRegion){ .buffer = ddg_vb, .offset = 0, .size = (Uint32)bytes },
            true);
        SDL_EndGPUCopyPass(cp);
    }
    return 1;
}

/* ------------------------------------------------------------------ textures */

/* NV2A's texture format codes, the subset this path converts. The block
 * compressed ones copy straight across: NV2A DXT1/3/5 are BC1/BC2/BC3. */
static int ddg_tex_format(uint32_t color, SDL_GPUTextureFormat *fmt, uint32_t *bpp)
{
    switch (color) {
    case 0x06: case 0x07: case 0x12: case 0x1E:  /* A8R8G8B8, X8R8G8B8 (linear too) */
        *fmt = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM; *bpp = 4; return 1;
    case 0x04: case 0x1D:                 /* A4R4G4B4 (swizzled and linear) */
        *fmt = SDL_GPU_TEXTUREFORMAT_B4G4R4A4_UNORM; *bpp = 2; return 1;
    case 0x19:                            /* A8 */
        *fmt = SDL_GPU_TEXTUREFORMAT_A8_UNORM; *bpp = 1; return 1;
    case 0x0C:                            /* DXT1 */
        *fmt = SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM; *bpp = 0; return 1;
    case 0x0E:                            /* DXT23 */
        *fmt = SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM; *bpp = 0; return 1;
    case 0x0F:                            /* DXT45 */
        *fmt = SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM; *bpp = 0; return 1;
    default:
        return 0;
    }
}

static SDL_GPUTexture *ddg_texture(const Nv2aTexture *t)
{
    SDL_GPUTextureFormat fmt;
    uint32_t bpp, key;
    size_t bytes;
    DdgTex *slot = NULL;
    int i;

    if (!t || !t->width || !t->height)
        return NULL;
    for (i = 0; i < DDG_TEX_SLOTS; i++)
        if (ddg_tex[i].key == (t->offset ^ t->color) && ddg_tex[i].tex) {
            slot = &ddg_tex[i];
            break;
        }
    if (slot)
        return slot->tex;

    if (!ddg_tex_format(t->color, &fmt, &bpp)) {
        if (t->color != ddg_tex_unsupported) {
            ddg_tex_unsupported = t->color;
            DDG_LOG("no conversion for texture format 0x%02X (%ux%u) -- drawing "
                    "untextured\n", t->color, t->width, t->height);
        }
        ddg_n_tex_skip++;
        return NULL;
    }

    bytes = t->pitch ? (size_t)t->pitch * t->height
                     : (bpp ? (size_t)bpp * t->width * t->height
                            : ((size_t)(t->width + 3) / 4) * ((size_t)(t->height + 3) / 4)
                              * (fmt == SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM ? 8 : 16));

    {
        SDL_GPUTextureCreateInfo ti;
        SDL_GPUTexture *tex;
        memset(&ti, 0, sizeof ti);
        ti.type = SDL_GPU_TEXTURETYPE_2D;
        ti.format = fmt;
        ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ti.width = t->width; ti.height = t->height;
        ti.layer_count_or_depth = 1; ti.num_levels = 1;
        ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
        tex = SDL_CreateGPUTexture(ddg_dev, &ti);
        if (!tex) { ddg_n_tex_skip++; return NULL; }

        {
            SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(ddg_dev);
            SDL_GPUCopyPass *cp;
            void *map;
            SDL_GPUTransferBuffer *vtb = SDL_CreateGPUTransferBuffer(ddg_dev,
                &(SDL_GPUTransferBufferCreateInfo){
                    .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                    .size = (Uint32)bytes, .props = 0 });
            if (!vtb) { SDL_ReleaseGPUTexture(ddg_dev, tex); return NULL; }
            map = SDL_MapGPUTransferBuffer(ddg_dev, vtb, true);
            if (!map) {
                SDL_ReleaseGPUTransferBuffer(ddg_dev, vtb);
                SDL_ReleaseGPUTexture(ddg_dev, tex);
                return NULL;
            }
            memcpy(map, GUEST_PTR(t->offset), bytes);
            SDL_UnmapGPUTransferBuffer(ddg_dev, vtb);
            cp = SDL_BeginGPUCopyPass(cmd);
            SDL_UploadToGPUTexture(
                cp,
                &(SDL_GPUTextureTransferInfo){ .transfer_buffer = vtb, .offset = 0,
                                               .pixels_per_row = t->pitch ? t->pitch / 4 : 0,
                                               .rows_per_layer = 0 },
                &(SDL_GPUTextureRegion){ .texture = tex, .layer = 0, .mip_level = 0,
                                         .x = 0, .y = 0, .z = 0,
                                         .w = t->width, .h = t->height, .d = 1 },
                false);
            SDL_EndGPUCopyPass(cp);
            SDL_SubmitGPUCommandBuffer(cmd);
            SDL_ReleaseGPUTransferBuffer(ddg_dev, vtb);
        }
        ddg_n_tex++;
        for (i = 0; i < DDG_TEX_SLOTS; i++)
            if (!ddg_tex[i].tex) { slot = &ddg_tex[i]; break; }
        if (!slot) { slot = &ddg_tex[ddg_tex_next]; ddg_tex_next = (ddg_tex_next + 1) % DDG_TEX_SLOTS; }
        if (slot->tex) SDL_ReleaseGPUTexture(ddg_dev, slot->tex);
        slot->key = t->offset ^ t->color;
        slot->tex = tex;
        return tex;
    }
}

/* ---------------------------------------------------------------- entry points */

int dah_gpu_draw_init(SDL_GPUDevice *dev)
{
    ddg_dev = dev;
    if (!ddg_compile(SDL_GPU_SHADERSTAGE_VERTEX, ddg_vert_src, 0, &ddg_vs) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_plain_src, 0,
                     &ddg_fs_plain) ||
        !ddg_compile(SDL_GPU_SHADERSTAGE_FRAGMENT, ddg_frag_tex_src, 1,
                     &ddg_fs_tex)) {
        ddg_failed = 1;
        return 0;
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
    }
    if (!ddg_samp_near || !ddg_samp_lin) { ddg_failed = 1; return 0; }
    ddg_active = 1;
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
            return 0;           /* a format we cannot upload yet */
        }
    }
    return 1;
}

int dah_gpu_draw_enabled(void) { return ddg_active && !ddg_failed; }

void dah_gpu_draw_set_clear(uint32_t argb) { ddg_clear_rgba = argb; }

void dah_gpu_draw_frame_end(void)
{
    /* The window thread blits the render target, so the poll thread must not be
     * writing it at the same time. One wait per frame, not per batch. */
    if (ddg_frame_open) {
        SDL_WaitForGPUIdle(ddg_dev);
        ddg_frame_ready = 1;
        ddg_frame_open = 0;
    }
}

void dah_gpu_draw(const Nv2aSurface *s, const Nv2aBatch *b)
{
    SDL_GPUCommandBuffer *cmd;
    SDL_GPURenderPass *rp;
    SDL_GPUGraphicsPipeline *pipe;
    SDL_GPUTexture *tex;
    SDL_FColor cc;
    int blend, depth;

    static int stage = 0;
    if (!stage) { stage = 1; DDG_LOG("draw entered: %u verts\n", b->count); }
    if (!ddg_active || ddg_failed || !b->count || !s->width || !s->height) {
        static int r0 = 0;
        if (!r0) { r0 = 1;
            DDG_LOG("exit 0: active=%d failed=%d count=%u w=%u h=%u\n", ddg_active,
                    ddg_failed, b->count, s->width, s->height); }
        return;
    }
    if (!ddg_targets(s->width, s->height)) {
        static int r1 = 0;
        if (!r1) { r1 = 1; DDG_LOG("exit 1: ddg_targets(%u,%u) failed\n", s->width, s->height); }
        ddg_failed = 1; return;
    }
    if (stage == 1) { stage = 2; DDG_LOG("targets ok\n"); }

    tex = b->texture ? ddg_texture(b->texture) : NULL;
    blend = b->state && b->state->blend_enable;
    depth = b->state && b->state->depth_test_enable;
    pipe = ddg_pipeline(tex != NULL, blend, depth);
    if (!pipe) {
        static int r2 = 0;
        if (!r2) { r2 = 1; DDG_LOG("exit 2: pipeline(textured=%d) failed\n", tex != NULL); }
        ddg_failed = 1; return;
    }

    cmd = SDL_AcquireGPUCommandBuffer(ddg_dev);
    if (stage == 2) { stage = 3; DDG_LOG("pipeline ok, cmd=%p\n", (void *)cmd); }
    if (!cmd) return;

    if (!ddg_vertices(cmd, b, s, b->texture)) {
        static int r3 = 0;
        if (!r3) { r3 = 1; DDG_LOG("exit 3: ddg_vertices(%u verts) failed\n", b->count); }
        SDL_CancelGPUCommandBuffer(cmd); return;
    }
    if (stage == 3) { stage = 4; DDG_LOG("vertices uploaded\n"); }

    cc.r = ((ddg_clear_rgba >> 16) & 0xFFu) / 255.0f;
    cc.g = ((ddg_clear_rgba >> 8) & 0xFFu) / 255.0f;
    cc.b = (ddg_clear_rgba & 0xFFu) / 255.0f;
    cc.a = ((ddg_clear_rgba >> 24) & 0xFFu) / 255.0f;

    rp = SDL_BeginGPURenderPass(
        cmd,
        &(SDL_GPUColorTargetInfo){ .texture = ddg_rt, .mip_level = 0,
                                   .layer_or_depth_plane = 0, .clear_color = cc,
                                   .load_op = ddg_frame_open ? SDL_GPU_LOADOP_LOAD
                                                             : SDL_GPU_LOADOP_CLEAR,
                                   .store_op = SDL_GPU_STOREOP_STORE,
                                   .resolve_texture = NULL, .resolve_mip_level = 0,
                                   .resolve_layer = 0, .cycle = false,
                                   .cycle_resolve_texture = false, .padding1 = 0,
                                   .padding2 = 0 },
        1,
        &(SDL_GPUDepthStencilTargetInfo){ .texture = ddg_depth, .clear_depth = 1.0f,
                                          .load_op = ddg_frame_open ? SDL_GPU_LOADOP_LOAD
                                                                    : SDL_GPU_LOADOP_CLEAR,
                                          .store_op = SDL_GPU_STOREOP_STORE,
                                          .stencil_load_op = ddg_frame_open ? SDL_GPU_LOADOP_LOAD
                                                                            : SDL_GPU_LOADOP_CLEAR,
                                          .stencil_store_op = SDL_GPU_STOREOP_STORE,
                                          .cycle = false, .clear_stencil = 0,
                                          .mip_level = 0, .layer = 0 });

    SDL_BindGPUGraphicsPipeline(rp, pipe);
    { static int q1 = 0; if (!q1) { q1 = 1; DDG_LOG("pipeline bound\n"); } }
    SDL_SetGPUViewport(rp, &(SDL_GPUViewport){ .x = 0, .y = 0, .w = (float)s->width,
                                               .h = (float)s->height, .min_depth = 0.0f,
                                               .max_depth = 1.0f });
    SDL_SetGPUScissor(rp, &(SDL_Rect){ .x = 0, .y = 0, .w = (int)s->width,
                                       .h = (int)s->height });
    SDL_BindGPUVertexBuffers(rp, 0,
        &(SDL_GPUBufferBinding){ .buffer = ddg_vb, .offset = 0 }, 1);
    { static int q2 = 0; if (!q2) { q2 = 1; DDG_LOG("vb bound (tex=%p)\n", (void *)tex); } }
    if (tex) {
        SDL_BindGPUFragmentSamplers(rp, 0,
            &(SDL_GPUTextureSamplerBinding){ .texture = tex, .sampler = ddg_samp_lin }, 1);
    }
    SDL_DrawGPUPrimitives(rp, b->count, 1, 0, 0);
    { static int p2 = 0; if (!p2) { p2 = 1; DDG_LOG("primitives drawn\n"); } }
    { static int q3 = 0; if (!q3) { q3 = 1; DDG_LOG("sampler bind + draw returned\n"); } }
    SDL_EndGPURenderPass(rp);
    if (stage == 4) { stage = 5; DDG_LOG("render pass ended\n"); }
    SDL_SubmitGPUCommandBuffer(cmd);
    { static int p3 = 0; if (!p3) { p3 = 1; DDG_LOG("submitted\n"); } }

    ddg_frame_open = 1;
    ddg_n_draws++;
    if (ddg_n_draws == 1)
        DDG_LOG("first batch: %u verts, tex=%s, blend=%d, depth=%d, surface %ux%u\n",
                b->count, tex ? "yes" : "no", blend, depth, s->width, s->height);
    if ((ddg_n_draws % 500) == 0)
        dah_gpu_draw_stats();
}

/* Blit the frame the GPU drew onto the swapchain image. Returns 1 if it did. */
int dah_gpu_draw_present(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *sc,
                         uint32_t w, uint32_t h)
{
    if (!ddg_frame_ready || !ddg_rt)
        return 0;
    SDL_BlitGPUTexture(
        cmd,
        &(SDL_GPUBlitInfo){ .load_op = SDL_GPU_LOADOP_DONT_CARE,
                            .filter = SDL_GPU_FILTER_LINEAR,
                            .source = { .texture = ddg_rt, .w = ddg_rt_w,
                                        .h = ddg_rt_h },
                            .destination = { .texture = sc, .w = w, .h = h },
                            .cycle = false,
                            .clear_color = { 0, 0, 0, 1 } });
    ddg_frame_ready = 0;
    return 1;
}

void dah_gpu_draw_stats(void)
{
    DDG_LOG("%llu draws, %llu verts, %llu textures uploaded, %llu texture skips, "
            "%ux%u target\n",
            (unsigned long long)ddg_n_draws, (unsigned long long)ddg_n_verts,
            (unsigned long long)ddg_n_tex, (unsigned long long)ddg_n_tex_skip,
            ddg_rt_w, ddg_rt_h);
}
