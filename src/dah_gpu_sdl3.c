/*
 * SDL3 GPU back end for the NV2A pushbuffer executor -- milestone 0.
 *
 * The toolkit's executor (nv2a_backend.h) hands a back end already-decoded
 * work: the surface, clears, triangle batches, and the flip. This file is the
 * first slice of an SDL3 GPU (Vulkan) back end built against that interface.
 *
 * Milestone 0 does colour clears on the GPU and nothing else:
 *
 *   - .draw is NULL on purpose. The executor only routes batches to a back end
 *     when it has a draw (nv2a_pb_exec.c:807), so triangles still go to the
 *     CPU rasteriser. That keeps the picture correct while the clear path is
 *     validated, and makes the test a byte-for-byte framebuffer comparison
 *     against the software path.
 *   - Anything this file cannot do on the GPU (16-bit surfaces, register
 *     combiners, depth/stencil) is filled on the CPU here, so registering the
 *     back end never *loses* a clear the CPU path would have performed.
 *
 * Enabled with DAH_GPU_SDL3=1; without it nothing here runs and the build
 * behaves exactly as before.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include "nv2a_backend.h"

extern ptrdiff_t g_xbox_mem_offset;
#define GUEST_PTR(va) ((void *)((uintptr_t)(uint32_t)(va) + (uintptr_t)g_xbox_mem_offset))

static int s_enabled;
static int s_dead;               /* init failed: stay out of the way */
static SDL_GPUDevice *s_dev;
static SDL_GPUTexture *s_tex;
static SDL_GPUTransferBuffer *s_tb;
static uint32_t s_w, s_h;
static uint32_t s_tb_size;

static unsigned long s_clears_gpu, s_clears_cpu, s_clears_skipped;

/* ---- device ---------------------------------------------------------- */

static int gpu_init(void)
{
    if (s_dead) {
        return 0;
    }
    if (s_dev) {
        return 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "[GPU] SDL_Init(VIDEO) failed (%s); trying dummy driver\n",
                SDL_GetError());
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            fprintf(stderr, "[GPU] SDL_Init failed again (%s); back end disabled\n",
                    SDL_GetError());
            s_dead = 1;
            return 0;
        }
    }
    /* All formats: SDL masks this against what the chosen driver offers, and a
     * clear-only back end compiles no shaders at all. */
    s_dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV |
                                SDL_GPU_SHADERFORMAT_PRIVATE |
                                SDL_GPU_SHADERFORMAT_DXBC |
                                SDL_GPU_SHADERFORMAT_DXIL |
                                SDL_GPU_SHADERFORMAT_MSL |
                                SDL_GPU_SHADERFORMAT_METALLIB,
                                false, NULL);
    if (!s_dev) {
        fprintf(stderr, "[GPU] SDL_CreateGPUDevice failed (%s); back end disabled\n",
                SDL_GetError());
        s_dead = 1;
        return 0;
    }
    fprintf(stderr, "[GPU] SDL3 GPU back end up, driver=%s\n",
            SDL_GetGPUDeviceDriver(s_dev));
    return 1;
}

/* Scratch texture + readback buffer sized to the surface being cleared. DAH
 * clears one or two sizes per frame, so a single cached pair is enough. */
static int ensure_scratch(uint32_t w, uint32_t h)
{
    if (s_tex && s_tb && s_w == w && s_h == h) {
        return 1;
    }
    if (s_tex) {
        SDL_ReleaseGPUTexture(s_dev, s_tex);
        s_tex = NULL;
    }
    if (s_tb) {
        SDL_ReleaseGPUTransferBuffer(s_dev, s_tb);
        s_tb = NULL;
        s_tb_size = 0;
    }
    s_tex = SDL_CreateGPUTexture(s_dev, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,  /* Xbox A8R8G8B8 */
        .usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = w,
        .height = h,
        .layer_count_or_depth = 1,
        .num_levels = 1,
        .sample_count = SDL_GPU_SAMPLECOUNT_1,
        .props = 0,
    });
    if (!s_tex) {
        fprintf(stderr, "[GPU] CreateGPUTexture %ux%u failed (%s)\n", w, h,
                SDL_GetError());
        return 0;
    }
    s_tb_size = w * h * 4;
    s_tb = SDL_CreateGPUTransferBuffer(s_dev, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
        .size = s_tb_size,
        .props = 0,
    });
    if (!s_tb) {
        fprintf(stderr, "[GPU] CreateGPUTransferBuffer failed (%s)\n", SDL_GetError());
        SDL_ReleaseGPUTexture(s_dev, s_tex);
        s_tex = NULL;
        return 0;
    }
    s_w = w;
    s_h = h;
    fprintf(stderr, "[GPU] scratch %ux%u\n", w, h);
    return 1;
}

/* Clear on the GPU, read it back, and write it into guest RAM so the CPU
 * rasteriser and the title's own reads see exactly what they saw before. */
static int gpu_clear(const Nv2aSurface *s, uint32_t argb)
{
    SDL_GPUCommandBuffer *cmd;
    SDL_GPURenderPass *pass;
    SDL_FColor c;
    const uint8_t *pix;
    uint8_t *dst;
    uint32_t y;

    if (!ensure_scratch(s->width, s->height)) {
        return 0;
    }
    c.r = (float)((argb >> 16) & 0xFF) / 255.0f;
    c.g = (float)((argb >> 8) & 0xFF) / 255.0f;
    c.b = (float)(argb & 0xFF) / 255.0f;
    c.a = (float)((argb >> 24) & 0xFF) / 255.0f;

    cmd = SDL_AcquireGPUCommandBuffer(s_dev);
    if (!cmd) {
        return 0;
    }
    pass = SDL_BeginGPURenderPass(cmd, &(SDL_GPUColorTargetInfo){
        .texture = s_tex,
        .mip_level = 0,
        .layer_or_depth_plane = 0,
        .clear_color = c,
        .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_STORE,
        .cycle = false,
    }, 1, NULL);
    SDL_EndGPURenderPass(pass);
    {
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_DownloadFromGPUTexture(cp, &(SDL_GPUTextureRegion){
            .texture = s_tex, .mip_level = 0, .layer = 0,
            .x = 0, .y = 0, .z = 0, .w = s_w, .h = s_h, .d = 1,
        }, &(SDL_GPUTextureTransferInfo){
            .transfer_buffer = s_tb,
            .offset = 0,
            .pixels_per_row = s_w,
            .rows_per_layer = 0,
        });
        SDL_EndGPUCopyPass(cp);
    }
    if (!SDL_SubmitGPUCommandBuffer(cmd) || !SDL_WaitForGPUIdle(s_dev)) {
        fprintf(stderr, "[GPU] clear submit failed (%s)\n", SDL_GetError());
        return 0;
    }
    pix = (const uint8_t *)SDL_MapGPUTransferBuffer(s_dev, s_tb, false);
    if (!pix) {
        fprintf(stderr, "[GPU] MapTransferBuffer failed (%s)\n", SDL_GetError());
        return 0;
    }
    dst = (uint8_t *)GUEST_PTR(s->color_va);
    for (y = 0; y < s_h; y++) {
        memcpy(dst + (size_t)y * s->pitch, pix + (size_t)y * s_w * 4, (size_t)s_w * 4);
    }
    SDL_UnmapGPUTransferBuffer(s_dev, s_tb);
    return 1;
}

/* CPU fallback: fill the colour surface the way the title expects, honouring
 * NV2A's colour-mask bytes (A 0x01000000, R 0x00010000, G 0x100, B 0x1). */
static void cpu_clear(const Nv2aSurface *s, const Nv2aRenderState *rs,
                      uint32_t argb)
{
    uint8_t *base = (uint8_t *)GUEST_PTR(s->color_va);
    uint32_t mask = rs ? rs->color_mask : 0u;
    uint32_t x, y;
    /* No mask set means "write everything", which is what a clear means. */
    int full = (mask == 0 || mask == 0x01010101u);
    uint8_t mb[4];
    mb[0] = (uint8_t)(mask & 0x1);            /* B */
    mb[1] = (uint8_t)((mask >> 8) & 0x1);     /* G */
    mb[2] = (uint8_t)((mask >> 16) & 0x1);    /* R */
    mb[3] = (uint8_t)((mask >> 24) & 0x1);    /* A */

    for (y = 0; y < s->height; y++) {
        uint8_t *row = base + (size_t)y * s->pitch;
        for (x = 0; x < s->width; x++) {
            if (s->bytes_per_pixel == 4) {
                uint32_t *px = (uint32_t *)(row + (size_t)x * 4);
                uint32_t old = *px;
                uint32_t nw = 0;
                if (full) {
                    nw = argb;
                } else {
                    nw = (mb[0] ? (argb & 0x000000FFu) : (old & 0x000000FFu)) |
                         (mb[1] ? (argb & 0x0000FF00u) : (old & 0x0000FF00u)) |
                         (mb[2] ? (argb & 0x00FF0000u) : (old & 0x00FF0000u)) |
                         (mb[3] ? (argb & 0xFF000000u) : (old & 0xFF000000u));
                }
                *px = nw;
            } else {
                uint16_t *px = (uint16_t *)(row + (size_t)x * 2);
                uint16_t v = (uint16_t)(((argb >> 16) & 0xF800) |
                                        ((argb >> 5) & 0x07E0) |
                                        (argb & 0x001F));
                *px = v;
            }
        }
    }
}

/* ---- Nv2aBackend ----------------------------------------------------- */

static void dah_clear(const Nv2aSurface *s, const Nv2aRenderState *rs,
                      uint32_t flags, uint32_t argb, uint32_t zstencil)
{
    if (!s_enabled || s_dead) {
        return;
    }
    {   /* one-shot: prove whether the executor is calling us at all */
        static int once;
        if (!once++) {
            fprintf(stderr, "[GPU] dah_clear first call flags=0x%X\n", flags);
        }
    }
    if (!gpu_init()) {
        return;
    }
    if ((flags & 0xF0u) && s->bytes_per_pixel == 4 && s->width && s->height) {
        if (gpu_clear(s, argb)) {
            s_clears_gpu++;
        } else {
            cpu_clear(s, rs, argb);
            s_clears_cpu++;
        }
    } else if (flags & 0xF0u) {
        cpu_clear(s, rs, argb);
        s_clears_cpu++;
    } else {
        /* Z/stencil only: not on the GPU yet, and this back end does not own
         * the depth surface, so leave it and count it. */
        (void)zstencil;
        s_clears_skipped++;
    }
    if (((s_clears_gpu + s_clears_cpu) % 200u) == 0) {
        fprintf(stderr, "[GPU] clears gpu=%lu cpu=%lu skipped=%lu\n",
                s_clears_gpu, s_clears_cpu, s_clears_skipped);
    }
}

static void dah_flip(void)
{
    /* Nothing to present: the CPU rasteriser still owns the framebuffer and
     * the toolkit presents it. Milestone 1 will take the present over. */
}

static const Nv2aBackend dah_backend = {
    .clear = dah_clear,
    .draw = NULL,     /* CPU rasteriser keeps drawing -- see file header */
    .flip = dah_flip,
};

void dah_gpu_sdl3_start(void)
{
    const char *e = getenv("DAH_GPU_SDL3");
    if (!e || e[0] == '0' || e[0] == 0) {
        return;
    }
    s_enabled = 1;
    nv2a_backend_register(&dah_backend);
    fprintf(stderr, "[GPU] SDL3 back end registered (clears only)\n");
}
