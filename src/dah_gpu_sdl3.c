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
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#if !defined(_WIN32)
#include <sys/resource.h>
#endif

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include "nv2a_backend.h"
#include "keyboard.h"
#include "dah_vr_present.h"
#include "dah_xr.h"
#include "dah_xr_gpu.h"

extern ptrdiff_t g_xbox_mem_offset;
/* Scanout surface the title asked for, recorded by src/dah_fb_stub.c. */
void dah_fb_flip_get(uint32_t *va, uint32_t *pitch, uint32_t *aa);

/* GPU rasterisation of batches, in src/dah_gpu_draw.c. */
int  dah_gpu_draw_init(SDL_GPUDevice *dev);
int  dah_gpu_draw_enabled(void);
void dah_gpu_draw(const Nv2aSurface *s, const Nv2aBatch *b);
int  dah_gpu_draw_program(const Nv2aSurface *s, const Nv2aProgramBatch *b);
void dah_gpu_draw_vsh_toggle(void);
void dah_readable_summary(void);
int  dah_settings_available(void);   /* src/dah_settings.c: the F1 menu */
int  dah_settings_menu_open(void);
int  dah_settings_key(int mk);
void dah_gpu_draw_zalias_toggle(void);
int  dah_gpu_draw_publish(uint32_t va, const uint8_t *lut);
int  dah_gpu_draw_present_ready(void);
int  dah_gpu_draw_present(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *swap,
                          SDL_GPUTextureFormat fmt, uint32_t dw, uint32_t dh);
void dah_gpu_draw_present_done(void);
int  dah_gpu_draw_accepts(const Nv2aSurface *s, const Nv2aRenderState *rs,
                          const Nv2aTexture *tex);
void dah_gpu_draw_frame_end(void);
void dah_gpu_draw_dump(void);
void dah_gpu_draw_set_clear(uint32_t argb);
void dah_gpu_draw_clear(const Nv2aSurface *s, const Nv2aRenderState *rs,
                        uint32_t flags, uint32_t argb, uint32_t zstencil);
int  dah_gpu_draw_download(uint32_t va, uint8_t **buf, size_t *cap,
                           uint32_t *w, uint32_t *h);
void dah_gpu_draw_consume(void);
int  dah_gpu_draw_frame_ready(void);

#define GUEST_PTR(va) ((void *)((uintptr_t)(uint32_t)(va) + (uintptr_t)g_xbox_mem_offset))

static int s_enabled;
static int s_dead;               /* init failed: stay out of the way */
static SDL_GPUDevice *s_dev;
static SDL_GPUTexture *s_tex;
static SDL_GPUTransferBuffer *s_tb;
static uint32_t s_w, s_h;
static uint32_t s_tb_size;

static unsigned long s_clears_gpu, s_clears_cpu, s_clears_skipped;

/* The surface the game draws into moves: the shell renders one, the Bink
 * intro another. Presenting a fixed address shows a stale or half-drawn
 * surface, which is the flashing seen over the menu. dah_clear records the
 * surface the executor last cleared and that is what goes on screen. */
static uint32_t s_cur_va, s_cur_w, s_cur_h, s_cur_pitch;

static uint32_t env_u32(const char *name, uint32_t dflt);

/* Snapshot taken at the flip, on the executor thread. Copying the guest
 * framebuffer from the window thread raced the CPU rasteriser mid-frame, so
 * the window showed a cleared star field with the objects landing on top of
 * it -- visible as flicker that looked like a redraw. The flip is the only
 * moment a frame is complete, so that is where the copy belongs. */
static uint8_t *s_snap;
static int s_writeback;   /* DAH_GPU_WRITEBACK: see the flip path */
/* The window draws the frame from the GPU (dah_gpu_draw_present) instead of
 * a CPU snapshot. On with a window and the GPU draw path; DAH_GPU_PRESENT=0
 * restores the snapshot route. */
static int s_gpu_present;
static int s_xr;                 /* the device came from the headset's runtime */
static int window_wanted(void);   /* below: DAH_GPU_SDL3 on and no DAH_GPU_NOWIN */
static volatile unsigned long s_published;   /* frames handed to the window */
static size_t s_snap_sz;
static uint32_t s_snap_w, s_snap_h;
static pthread_mutex_t s_snap_mu = PTHREAD_MUTEX_INITIALIZER;

/* Screenshots from the game itself, as PNG, out of the snapshot above -- the
 * frame exactly as it is about to be presented, with no compositor, focus or
 * desktop involved, and with or without a window.
 *   DAH_SHOT_DIR=<dir> DAH_SHOT_AT=40,150,200   seconds after start-up: the
 *       first flip at or after each time is saved as <dir>/shot<secs>.png
 *   DAH_SHOT_LOOP=2988,3571   frame-counter loops since the first pad poll (the
 *       DAH_ROUTE / tools/xemu_lab.py clock): saved as <dir>/loop<n>.png
 *   F12 in the window saves <dir or "screenshots">/f12-<n>.png */
#define SHOT_MAX 512
static double s_shot_at[SHOT_MAX];
static int s_nshots, s_shot_next;
static long s_shot_loop[SHOT_MAX];
static int s_nloops, s_loop_next;
long dah_route_loop(void);
static volatile int s_shot_req;
static char s_shot_dir[256];
static double s_t0;

/* ---- device ---------------------------------------------------------- */

static int gpu_init_inner(void)
{
    if (s_dead) {
        return 0;
    }
    if (s_dev) {
        return 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        /* No display (headless). "offscreen" still offers Vulkan, which the
         * GPU device needs; "dummy" does not, so it is the last resort. */
        fprintf(stderr, "[GPU] SDL_Init(VIDEO) failed (%s); trying offscreen driver\n",
                SDL_GetError());
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        }
        if (!SDL_WasInit(SDL_INIT_VIDEO) && !SDL_Init(SDL_INIT_VIDEO)) {
            fprintf(stderr, "[GPU] SDL_Init failed again (%s); back end disabled\n",
                    SDL_GetError());
            s_dead = 1;
            return 0;
        }
    }
    /* The draw path (dah_gpu_draw.c) hands SDL SPIR-V only. Asking for every
     * format let SDL choose Direct3D 12 on Windows (it did under Wine), where
     * the draw path has no shaders it can load. So ask for SPIR-V first, which
     * selects Vulkan; only if there is no Vulkan, take any driver: SDL masks
     * the request against what it offers, and a clear-only back end compiles
     * no shaders at all. macOS has no SPIR-V driver; it keeps the all-formats
     * request (docs/macos-build-plan.md). */
    if (dah_xr_wanted())
        s_xr = (s_dev = dah_xr_create_device()) != NULL;
#if !defined(__APPLE__)
    if (!s_dev)
        s_dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV,
                                env_u32("DAH_GPU_DEBUG", 0) ? true : false, NULL);
    if (!s_dev)
        fprintf(stderr, "[GPU] no SPIR-V (Vulkan) device (%s); trying any driver,"
                " the draw path will be unavailable\n", SDL_GetError());
#endif
    if (!s_dev)
        s_dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV |
                                SDL_GPU_SHADERFORMAT_PRIVATE |
                                SDL_GPU_SHADERFORMAT_DXBC |
                                SDL_GPU_SHADERFORMAT_DXIL |
                                SDL_GPU_SHADERFORMAT_MSL |
                                SDL_GPU_SHADERFORMAT_METALLIB,
                                env_u32("DAH_GPU_DEBUG", 0) ? true : false, NULL);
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

/* gpu_init can be reached from the poll thread (first clear) and from the
 * window thread at the same time, so it is serialised. */
static pthread_mutex_t s_mu = PTHREAD_MUTEX_INITIALIZER;

static int gpu_init(void)
{
    int ok;
    pthread_mutex_lock(&s_mu);
    ok = gpu_init_inner();
    pthread_mutex_unlock(&s_mu);
    return ok;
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

/* Is this colour surface actually inside guest RAM? Xbox gives 64 MB at two
 * aliases (0x80000000 cached, 0x88000000 uncached); anything else is a pointer
 * the executor did not mean -- a swizzled or offset surface we do not model, or
 * a field read from a method we do not decode. Clearing through one writes over
 * unmapped host memory and takes the process down: the hangar crash was
 * cpu_clear faulting on a surface whose color_va was 0xFF3F4747, with every
 * guest register already zero because the fault landed on a host thread. */
static int surface_ok(const Nv2aSurface *s)
{
    uint32_t va = s->color_va;
    uint32_t off;
    uint32_t bpp = s->bytes_per_pixel ? s->bytes_per_pixel : 4;
    size_t need;

    if (va >= 0x80000000u && va < 0x84000000u)
        off = va - 0x80000000u;
    else if (va >= 0x88000000u && va < 0x8C000000u)
        off = va - 0x88000000u;
    else
        return 0;
    /* off is relative to a 64 MB window; the bound below is that window. */

    if (!s->width || !s->height || !s->pitch || bpp == 0 || bpp > 4)
        return 0;
    if (s->pitch < (uint32_t)s->width * bpp)
        return 0;

    need = (size_t)(s->height - 1) * s->pitch + (size_t)s->width * bpp;
    return (size_t)off + need <= 0x4000000u;   /* 64 MB, not 4 MB */
}

static void dah_clear(const Nv2aSurface *s, const Nv2aRenderState *rs,
                      uint32_t flags, uint32_t argb, uint32_t zstencil)
{
    if (!s_enabled || s_dead) {
        return;
    }
    if ((flags & 0xF0u) && !surface_ok(s)) {
        /* One line per distinct bad surface, not one per frame. */
        static uint32_t last_bad;
        if (s->color_va != last_bad) {
            last_bad = s->color_va;
            fprintf(stderr, "[GPU] skipping clear on unusable surface "
                            "va=0x%08X %ux%u pitch=%u bpp=%u\n",
                    s->color_va, s->width, s->height, s->pitch,
                    s->bytes_per_pixel);
            fflush(stderr);
        }
        if (!(flags & 0x3u))
            return;     /* nothing but colour was asked for */
        flags &= ~0xF0u;    /* keep the depth/stencil half */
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
        /* Remember what the executor is drawing into; that is what the window
         * shows. The shell and the intro use different surfaces. */
        s_cur_va = s->color_va;
        s_cur_w = s->width;
        s_cur_h = s->height;
        s_cur_pitch = s->pitch;
        /* The GPU render target is separate from guest memory, so it needs the
         * clear colour the title asked for, not whatever is in RAM. */
        dah_gpu_draw_set_clear(argb);
    }
    /* GPU draw path: perform the clear on the GPU target, depth and stencil
     * included (docs/gpu-audit.md finding 12). */
    /* On by default since 12-04: with the pipeline cache fixed (gpu-audit
     * finding 13) and clip-rectangle clears drawn (finding 12), these bring
     * back the HUD bars, radar, sky and beam -- the HUD relies on the title's
     * depth clears. DAH_GPU_DRAW_CLEARS=0 drops them for comparison. */
    if (dah_gpu_draw_enabled() && env_u32("DAH_GPU_DRAW_CLEARS", 1))
        dah_gpu_draw_clear(s, rs, flags, argb, zstencil);
    if (!env_u32("DAH_GPU_CLEARS", 0) && (flags & 0xF0u)) {
        /* Off by default. A GPU clear has to be waited on and read back before
         * the CPU rasteriser can draw into the surface, so it costs a full GPU
         * sync per clear and buys nothing until .draw exists. With it off the
         * back end still provides the window and present, and clears run on
         * the CPU exactly as the toolkit's own path did. */
        cpu_clear(s, rs, argb);
        s_clears_cpu++;
    } else if ((flags & 0xF0u) && s->bytes_per_pixel == 4 && s->width && s->height) {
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

/* ---- window + present ------------------------------------------------
 *
 * The toolkit's own framebuffer window (src/video/fb_present_sdl.c) is SDL2,
 * and SDL2 and SDL3 cannot both be live in one process: SDL_Init,
 * SDL_CreateWindow and friends share names, so the dynamic linker binds every
 * caller to whichever library wins and the loser gets a same-named function
 * with different semantics. That is why RECOMP_FB_WINDOW reports "SDL video
 * unavailable" once this file is in the binary. So when the GPU back end is
 * on, the window is ours, made with SDL3.
 *
 * Created lazily inside flip() because SDL wants the window created and used
 * from one thread, and the executor calls the back end on the NV2A poll
 * thread. SDL 3.4 presents implicitly when the command buffer that acquired
 * the swapchain texture is submitted -- there is no PresentGPUWindow call.
 */

static SDL_Window *s_win;
static SDL_GPUTexture *s_fb_tex;
static SDL_GPUTransferBuffer *s_up_tb;
static uint32_t s_fb_va = 0x80204000;   /* the surface the rasteriser draws into */
static uint32_t s_fb_w = 640, s_fb_h = 480, s_fb_pitch = 2560;
static int s_win_dead;
static volatile int s_new_frame;   /* set by the executor, drained by the window thread */
static uint32_t s_win_w, s_win_h;  /* window size, fixed at creation */
static unsigned long s_presents;
static uint64_t s_fps_last;
static unsigned long s_fps_n;

static uint32_t env_u32(const char *name, uint32_t dflt)
{
    const char *e = getenv(name);
    if (!e || !*e) {
        return dflt;
    }
    return (uint32_t)strtoul(e, NULL, 0);
}

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + ts.tv_nsec / 1e9;
}

static void shots_load(void)
{
    const char *d = getenv("DAH_SHOT_DIR");
    const char *at = getenv("DAH_SHOT_AT");
    snprintf(s_shot_dir, sizeof s_shot_dir, "%s", d && *d ? d : "screenshots");
    while (at && *at && s_nshots < SHOT_MAX) {
        char *end;
        double t = strtod(at, &end);
        if (end == at)
            break;
        s_shot_at[s_nshots++] = t;
        at = (*end == ',') ? end + 1 : end;
    }
    at = getenv("DAH_SHOT_LOOP");
    while (at && *at && s_nloops < SHOT_MAX) {
        char *end;
        long l = strtol(at, &end, 0);
        if (end == at)
            break;
        s_shot_loop[s_nloops++] = l;
        at = (*end == ',') ? end + 1 : end;
    }
    if (s_nshots || s_nloops)
        fprintf(stderr, "[SHOT] %d timed + %d loop-count screenshots armed into %s/\n",
                s_nshots, s_nloops, s_shot_dir);
}

/* Called with s_snap_mu held, right after the snapshot was refreshed. */
static void shot_save_locked(const char *name)
{
    char path[512];
    SDL_Surface *sf;
    if (!s_snap || !s_snap_w || !s_snap_h)
        return;
    SDL_CreateDirectory(s_shot_dir);
    snprintf(path, sizeof path, "%s/%s.png", s_shot_dir, name);
    /* The snapshot is B,G,R,X in memory (B8G8R8A8 on the GPU path, X8R8G8B8
     * guest surfaces on the CPU path); alpha is not meaningful, so XRGB. */
    sf = SDL_CreateSurfaceFrom((int)s_snap_w, (int)s_snap_h,
                               SDL_PIXELFORMAT_XRGB8888, s_snap,
                               (int)s_snap_w * 4);
    if (sf && SDL_SavePNG(sf, path))
        fprintf(stderr, "[SHOT] %s (%ux%u) at %.1fs\n", path, s_snap_w,
                s_snap_h, now_s() - s_t0);
    else
        fprintf(stderr, "[SHOT] %s failed: %s\n", path, SDL_GetError());
    SDL_DestroySurface(sf);
    /* DAH_SHOT_VA=0x80DBE000[:w:h:pitch] also saves that guest surface as it is
     * in guest memory right now (A8R8G8B8, alpha kept), to see what a texture
     * the title copied for itself actually contains. Default 640x480. */
    {
        const char *va_s = getenv("DAH_SHOT_VA");
        if (va_s && *va_s) {
            unsigned va = 0, w = 640, h = 480, pitch = 0;
            sscanf(va_s, "%x:%u:%u:%u", &va, &w, &h, &pitch);
            if (!pitch)
                pitch = w * 4;
            snprintf(path, sizeof path, "%s/%s-va%08X.png", s_shot_dir, name, va);
            sf = SDL_CreateSurfaceFrom((int)w, (int)h, SDL_PIXELFORMAT_ARGB8888,
                                       GUEST_PTR(va), (int)pitch);
            if (sf && SDL_SavePNG(sf, path))
                fprintf(stderr, "[SHOT] %s (guest 0x%08X %ux%u)\n", path, va, w, h);
            SDL_DestroySurface(sf);
        }
    }
}

extern unsigned long dah_gpu_flips;

static void shot_maybe_locked(void)
{
    double t = now_s() - s_t0;
    while (s_shot_next < s_nshots && t >= s_shot_at[s_shot_next]) {
        char name[64];
        snprintf(name, sizeof name, "shot%g", s_shot_at[s_shot_next]);
        s_shot_next++;
        /* the flip count ties the image to per-draw logs (DAH_GPU_INPUT_ALL) */
        fprintf(stderr, "[SHOT] %s at flip %lu\n", name, dah_gpu_flips);
        shot_save_locked(name);
    }
    while (s_loop_next < s_nloops && dah_route_loop() >= s_shot_loop[s_loop_next]) {
        char name[64];
        snprintf(name, sizeof name, "loop%ld", s_shot_loop[s_loop_next]);
        fprintf(stderr, "[SHOT] loop %ld reached (counter now +%ld)\n",
                s_shot_loop[s_loop_next], dah_route_loop());
        s_loop_next++;
        shot_save_locked(name);
    }
    if (s_shot_req) {
        static int n;
        char name[64];
        s_shot_req = 0;
        snprintf(name, sizeof name, "f12-%d-%ld", ++n, (long)time(NULL));
        shot_save_locked(name);
    }
}

/* Whether shot_maybe_locked would save something now: the GPU path downloads
 * the frame to the CPU only then (or for write-back). */
static int shot_due(void)
{
    return s_shot_req || (s_shot_next < s_nshots && now_s() - s_t0 >= s_shot_at[s_shot_next])
        || (s_loop_next < s_nloops && dah_route_loop() >= s_shot_loop[s_loop_next]);
}

/* Live keyboard. The toolkit maps Win32 virtual-key codes to Xbox buttons
 * (RECOMP_KEYBOARD=1) but nothing feeds it on POSIX -- the note in
 * win32_compat.c:1878 says it is waiting on the window port. This is that
 * feed: SDL3 key events in, VK codes out via xbox_InputKeySet.
 * Z/X/C/V are A/B/X/Y, arrows are the D-pad, Enter is Start. */
static int sdl_vk(SDL_Keycode k)
{
    switch (k) {
    case SDLK_RETURN:    return XBOX_VK_RETURN;
    case SDLK_ESCAPE:    return 0x1B;
    case SDLK_SPACE:     return 0x20;
    case SDLK_TAB:       return XBOX_VK_TAB;
    case SDLK_BACKSPACE: return XBOX_VK_BACK;
    case SDLK_LEFT:      return 0x25;
    case SDLK_UP:        return 0x26;
    case SDLK_RIGHT:     return 0x27;
    case SDLK_DOWN:      return 0x28;
    case SDLK_KP_2:      return XBOX_VK_NUMPAD2;
    case SDLK_KP_4:      return XBOX_VK_NUMPAD4;
    case SDLK_KP_6:      return XBOX_VK_NUMPAD6;
    case SDLK_KP_8:      return XBOX_VK_NUMPAD8;
    case SDLK_KP_ENTER:  return XBOX_VK_RETURN;
    case SDLK_LSHIFT:    return XBOX_VK_SHIFT;
    case SDLK_RSHIFT:    return XBOX_VK_SHIFT;
    case SDLK_LCTRL:     return XBOX_VK_CONTROL;
    case SDLK_RCTRL:     return XBOX_VK_CONTROL;
    default:
        /* Every letter, not a hand-picked few: the toolkit's key map
         * (keyboard.c xbox_key_map) uses W/S/D, Q/E and I/J/K/L too, and with
         * only Z X C V A B Y listed here the player could turn left and
         * nothing else. SDL3 letter keycodes are lowercase ASCII; Win32 VKs
         * are uppercase. */
        if (k >= SDLK_A && k <= SDLK_Z) {
            return 'A' + (int)(k - SDLK_A);
        }
        if (k >= SDLK_0 && k <= SDLK_9) {
            return 0x30 + (int)(k - SDLK_0);
        }
        if (k >= SDLK_F1 && k <= SDLK_F12) {
            return XBOX_VK_F1 + (int)(k - SDLK_F1);
        }
        return 0;
    }
}

static int vk_from_name(const char *name)
{
    /* Same names the toolkit's own input map uses, so a script written against
     * the docs works here unchanged. */
    struct { const char *n; int k; } t[] = {
        { "enter", XBOX_VK_RETURN }, { "return", XBOX_VK_RETURN },
        { "escape", 0x1B }, { "space", 0x20 },
        { "up", 0x26 }, { "down", 0x28 }, { "left", 0x25 }, { "right", 0x27 },
        { "z", 0x5A }, { "x", 0x58 }, { "a", 0x41 }, { "b", 0x42 },
        { "y", 0x59 }, { "c", 0x43 }, { "v", 0x56 }, { "start", XBOX_VK_RETURN },
        { "backspace", 0x08 }, { "back", 0x08 },        /* BACK: objectives menu */
        { "f1", -1 }, { "d", 0x44 },                    /* f1: the settings menu */
    };
    size_t i;
    for (i = 0; i < sizeof t / sizeof t[0]; i++)
        if (strcasecmp(t[i].n, name) == 0)
            return t[i].k;
    return 0;
}

/* Scripted input: DAH_KEYS="enter@3000-3200,down@5000-5100,enter@5200-5400".
 * Milliseconds since the window thread started; a bare "enter@3000" holds for
 * 120 ms. Driving input from inside the process rather than through the
 * compositor makes a run reproducible -- focus, workspace and the user's own
 * keyboard all stop mattering -- and it puts the key presses on the same clock
 * as the log lines they are meant to explain. */
#define DAH_KEY_MAX 64
static struct { int vk; long on, off; int down; } s_keys[DAH_KEY_MAX];
static int s_nkeys;

static void keys_load(void)
{
    const char *spec = getenv("DAH_KEYS");
    char buf[512];
    char *save = NULL, *tok;

    if (!spec || !*spec)
        return;
    snprintf(buf, sizeof buf, "%s", spec);
    for (tok = strtok_r(buf, ",", &save); tok && s_nkeys < DAH_KEY_MAX;
            tok = strtok_r(NULL, ",", &save)) {
        char *at = strchr(tok, '@');
        char name[32];
        long on, off;
        int vk;

        if (!at)
            continue;
        *at = 0;
        if (snprintf(name, sizeof name, "%s", tok) >= (int)sizeof name)
            continue;
        vk = vk_from_name(name);
        if (!vk)
            continue;
        on = strtol(at + 1, NULL, 10);
        off = on + 120;
        {
            char *dash = strchr(at + 1, '-');
            if (dash)
                off = strtol(dash + 1, NULL, 10);
        }
        s_keys[s_nkeys].vk = vk;
        s_keys[s_nkeys].on = on;
        s_keys[s_nkeys].off = off;
        s_keys[s_nkeys].down = 0;
        s_nkeys++;
    }
    if (s_nkeys)
        fprintf(stderr, "[GPU] scripted input armed: %d events\n", s_nkeys);
}

static void keys_apply(unsigned long now_ms)
{
    int i;
    for (i = 0; i < s_nkeys; i++) {
        int want = (long)now_ms >= s_keys[i].on && (long)now_ms < s_keys[i].off;
        if (want != s_keys[i].down) {
            int vk = s_keys[i].vk, mk = 0;
            s_keys[i].down = want;
            /* f1, and the arrows, escape and d while the menu is open, go to
             * the F1 menu as a real key would (pump_keys). */
            if (vk < 0 || dah_settings_menu_open()) {
                switch (vk) {
                case -1: mk = 1; break;
                case 0x26: mk = 2; break;
                case 0x28: mk = 3; break;
                case 0x25: mk = 4; break;
                case 0x27: mk = 5; break;
                case 0x1B: mk = 6; break;
                case 0x44: mk = 7; break;
                default: break;
                }
                if (want && mk)
                    dah_settings_key(mk);
                fprintf(stderr, "[GPU] scripted key %d for the menu %s at %lums\n",
                        mk, want ? "down" : "up", now_ms);
                continue;
            }
            xbox_InputKeySet(vk, want);
            fprintf(stderr, "[GPU] scripted key vk=0x%X %s at %lums\n",
                    s_keys[i].vk, want ? "down" : "up", now_ms);
        }
    }
}

/* ── in the background ─────────────────────────────────────── */

/* Android tells an app it is out of sight (Home, or the headset taken off) and
 * goes on running its threads. The game is then held (src/recomp_manual.c):
 * nobody is playing, and it would cost battery and heat. SDL stops the sound
 * itself. DAH_PAUSE_TEST=<from>,<for> does the same on the PC, in seconds from
 * the first call, to see how the game takes it. */
static volatile int s_app_hidden;

static bool SDLCALL app_life_watch(void *unused, SDL_Event *ev)
{
    (void)unused;
    if (ev->type == SDL_EVENT_DID_ENTER_BACKGROUND)
        s_app_hidden = 1;
    else if (ev->type == SDL_EVENT_DID_ENTER_FOREGROUND)
        s_app_hidden = 0;
    return true;
}

int dah_gpu_app_hidden(void)
{
    static int from = -1, len;
    static Uint64 t0;
    if (from < 0) {
        const char *e = getenv("DAH_PAUSE_TEST");
        t0 = SDL_GetTicks();
        if (!e || sscanf(e, "%d,%d", &from, &len) != 2 || from < 0)
            from = len = 0;
    }
    if (len) {
        Uint64 s = (SDL_GetTicks() - t0) / 1000;
        if (s >= (Uint64)from && s < (Uint64)(from + len))
            return 1;
    }
    return s_app_hidden;
}

static void pump_keys(void)
{
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
            int vk = sdl_vk(ev.key.key);
            static int seen;
            static unsigned char down[256];   /* keys held down in the game */
            /* The F1 settings menu (src/dah_settings.c). While it is open it
             * takes every key; the keys the game was holding are let go
             * when it opens, so nothing stays pressed underneath. */
            if (ev.type == SDL_EVENT_KEY_DOWN && dah_settings_available()) {
                int mk = 0, was_open = dah_settings_menu_open();
                switch (ev.key.key) {
                case SDLK_F1:     mk = 1; break;
                case SDLK_UP:     mk = 2; break;
                case SDLK_DOWN:   mk = 3; break;
                case SDLK_LEFT:   mk = 4; break;
                case SDLK_RIGHT:  mk = 5; break;
                case SDLK_ESCAPE: mk = 6; break;
                case SDLK_D:      mk = 7; break;
                default: break;
                }
                if (mk == 1 && ev.key.repeat)
                    continue;               /* F1 held: neither menu nor game */
                if (mk == 1 || was_open) {
                    if (mk)
                        dah_settings_key(mk);
                    if (!was_open) {
                        int k;
                        for (k = 0; k < 256; k++)
                            if (down[k]) {
                                xbox_InputKeySet(k, 0);
                                down[k] = 0;
                            }
                    }
                    continue;
                }
                if (was_open)
                    continue;
            } else if (ev.type == SDL_EVENT_KEY_UP && dah_settings_menu_open()) {
                continue;
            }
            if (vk > 0 && vk < 256)
                down[vk] = ev.type == SDL_EVENT_KEY_DOWN;
            if (!seen++) {
                fprintf(stderr, "[GPU] first key event: keycode 0x%X -> vk 0x%X (%s)\n",
                        (unsigned)ev.key.key, vk,
                        ev.type == SDL_EVENT_KEY_DOWN ? "down" : "up");
            }
            if (ev.key.key == SDLK_F12) {
                if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat)
                    s_shot_req = 1;     /* saved at the next flip */
            } else if (ev.key.key == SDLK_8) {
                if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat)
                    dah_gpu_draw_zalias_toggle();  /* shadow marks on/off */
            } else if (ev.key.key == SDLK_F10 || ev.key.key == SDLK_9) {
                if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat)
                    dah_gpu_draw_vsh_toggle();  /* GPU <-> CPU vertex programs */
            } else if (vk) {
                xbox_InputKeySet(vk, ev.type == SDL_EVENT_KEY_DOWN);
            }
        } else if (ev.type == SDL_EVENT_QUIT ||
                   ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            /* The window's close button quits the game. Before 12-04 this
             * only marked the window dead and the game kept running with no
             * window. _exit, not exit: the guest's threads are still running
             * and atexit teardown under them is not safe. */
            fprintf(stderr, "[GPU] window closed: quitting\n");
            dah_readable_summary();
            fflush(NULL);
            _exit(0);
        }
    }
}

static int window_init(void);
static void present_fb(void);

/* Wayland dispatches a connection from one thread at a time. The executor
 * calls the back end on the NV2A poll thread, but the game's main thread also
 * touches SDL (audio, and the toolkit's input path), so pumping events from
 * the poll thread raced the main thread and the title froze at 56 flips in
 * D3D_BlockOnTime. One thread owns the window and its events; the poll thread
 * only submits GPU work, which SDL GPU documents as thread-safe. */
void xbox_InputSetMainPump(int on);   /* toolkit input: we pump, it only reads */

static void *win_thread(void *arg)
{
    (void)arg;
    if (!gpu_init()) {
        return NULL;
    }
    if (!window_init()) {
        return NULL;
    }
    /* This loop pumps SDL's events, which also updates the gamepads; the
     * toolkit's XInput side must then only read them, never pump itself from
     * the guest's thread (on macOS events belong to the main thread). */
#if !defined(_WIN32)
    /* POSIX only: on Windows the toolkit reads controllers through native
     * XInput and never pumps SDL events, so there is nothing to hand over
     * (and no such function to link). */
    xbox_InputSetMainPump(1);
#endif
    SDL_AddEventWatch(app_life_watch, NULL);
    keys_load();
    for (;;) {
        uint64_t now;
        SDL_PumpEvents();
        pump_keys();
        keys_apply((unsigned long)SDL_GetTicks());
        if (s_new_frame) {
            s_new_frame = 0;
            present_fb();
        }
        /* Frame rate in the title bar: watching it is the quickest way to tell
         * "rendering slowly" from "not rendering at all", which the log's own
         * fps line does not distinguish. */
        now = SDL_GetTicks();
        if (now - s_fps_last >= 500) {
            unsigned long now_n = s_presents;
            double fps = (now_n - s_fps_n) * 1000.0 / (double)(now - s_fps_last);
            char title[128];
            snprintf(title, sizeof(title),
                     "Destroy All Humans! (static recomp) - %.1f fps", fps);
            SDL_SetWindowTitle(s_win, title);
            s_fps_last = now;
            s_fps_n = now_n;
        }
        SDL_Delay(8);
    }
    return NULL;
}

static int window_init(void)
{
    int scale = (int)env_u32("DAH_GPU_SCALE", 1);

    if (s_win_dead) {
        return 0;
    }
    if (s_win) {
        return 1;
    }
    s_fb_va = env_u32("DAH_GPU_FB_VA", s_fb_va);
    s_fb_w = env_u32("DAH_GPU_FB_W", s_fb_w);
    s_fb_h = env_u32("DAH_GPU_FB_H", s_fb_h);
    s_fb_pitch = env_u32("DAH_GPU_FB_PITCH", s_fb_pitch);

    /* The window's surface type follows the GPU driver: Metal on macOS
     * (there is no Vulkan there), Vulkan everywhere else. */
#if defined(__APPLE__)
#define DAH_WINDOW_SURFACE SDL_WINDOW_METAL
#else
#define DAH_WINDOW_SURFACE SDL_WINDOW_VULKAN
#endif
    s_win = SDL_CreateWindow("Destroy All Humans! (static recomp)",
                             (int)(s_fb_w * scale), (int)(s_fb_h * scale),
#if defined(__ANDROID__)    /* the whole screen: no status bar over the game */
                             SDL_WINDOW_FULLSCREEN |
#endif
                             DAH_WINDOW_SURFACE | SDL_WINDOW_RESIZABLE);
    if (!s_win) {
        fprintf(stderr, "[GPU] SDL_CreateWindow failed (%s); no window\n",
                SDL_GetError());
        s_win_dead = 1;
        return 0;
    }
    /* Without this the window has no swapchain and every
     * SDL_WaitAndAcquireGPUSwapchainTexture hands back a NULL texture. */
    if (!SDL_ClaimWindowForGPUDevice(s_dev, s_win)) {
        fprintf(stderr, "[GPU] ClaimWindowForGPUDevice failed (%s); no window\n",
                SDL_GetError());
        SDL_DestroyWindow(s_win);
        s_win = NULL;
        s_win_dead = 1;
        return 0;
    }
    {
        /* DAH_GPU_PRESENT_MODE=mailbox (default)|vsync|immediate. With VSYNC
         * (FIFO) on KWin the window waited 42.35 ms for every swapchain image
         * (12-05), capping it at ~23 fps while the game flipped 30; MAILBOX
         * waits 0.08 ms and shows every flip, still on the display's vblank. */
        const char *pm = getenv("DAH_GPU_PRESENT_MODE");
        SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_MAILBOX;   /* default */
        if (!pm || !*pm)
            pm = "mailbox";
        if (!strcmp(pm, "vsync"))
            mode = SDL_GPU_PRESENTMODE_VSYNC;
        else if (!strcmp(pm, "immediate"))
            mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
        if (mode != SDL_GPU_PRESENTMODE_VSYNC) {
            if (SDL_WindowSupportsGPUPresentMode(s_dev, s_win, mode) &&
                SDL_SetGPUSwapchainParameters(s_dev, s_win,
                                              SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode))
                fprintf(stderr, "[GPU] present mode %s\n", pm);
            else
                fprintf(stderr, "[GPU] present mode %s not available (%s); vsync\n",
                        pm, SDL_GetError());
        }
    }
    s_fb_tex = SDL_CreateGPUTexture(s_dev, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = s_fb_w, .height = s_fb_h,
        .layer_count_or_depth = 1, .num_levels = 1,
        .sample_count = SDL_GPU_SAMPLECOUNT_1, .props = 0,
    });
    s_up_tb = SDL_CreateGPUTransferBuffer(s_dev, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = s_fb_w * s_fb_h * 4,
        .props = 0,
    });
    if (!s_fb_tex || !s_up_tb) {
        fprintf(stderr, "[GPU] present resources failed (%s); no window\n",
                SDL_GetError());
        s_win_dead = 1;
        s_win = NULL;
        return 0;
    }
    fprintf(stderr, "[GPU] window open %ux%u from VA 0x%08X pitch %u\n",
            s_fb_w, s_fb_h, s_fb_va, s_fb_pitch);
    s_fps_last = SDL_GetTicks();
    s_fps_n = s_presents;
    s_win_w = s_fb_w * scale;
    s_win_h = s_fb_h * scale;
    return 1;
}

/* The presented surface can change size (intro vs shell), so the upload
 * texture and transfer buffer are rebuilt when it does. */
static int ensure_fb(uint32_t w, uint32_t h)
{
    if (s_fb_tex && s_up_tb && s_fb_w == w && s_fb_h == h) {
        return 1;
    }
    if (s_fb_tex) {
        SDL_ReleaseGPUTexture(s_dev, s_fb_tex);
        s_fb_tex = NULL;
    }
    if (s_up_tb) {
        SDL_ReleaseGPUTransferBuffer(s_dev, s_up_tb);
        s_up_tb = NULL;
    }
    s_fb_tex = SDL_CreateGPUTexture(s_dev, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = w, .height = h,
        .layer_count_or_depth = 1, .num_levels = 1,
        .sample_count = SDL_GPU_SAMPLECOUNT_1, .props = 0,
    });
    s_up_tb = SDL_CreateGPUTransferBuffer(s_dev, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = w * h * 4,
        .props = 0,
    });
    if (!s_fb_tex || !s_up_tb) {
        fprintf(stderr, "[GPU] present resources failed (%s)\n", SDL_GetError());
        return 0;
    }
    fprintf(stderr, "[GPU] presenting %ux%u from VA 0x%08X pitch %u\n",
            w, h, s_cur_va ? s_cur_va : s_fb_va, s_cur_pitch ? s_cur_pitch : s_fb_pitch);
    s_fb_w = w;
    s_fb_h = h;
    return 1;
}

static void present_fb(void)
{
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUTexture *sc = NULL;
    Uint32 sc_w = 0, sc_h = 0;
    uint8_t *dst;
    uint32_t w = s_snap_w ? s_snap_w : s_fb_w;
    uint32_t h = s_snap_h ? s_snap_h : s_fb_h;

    if (dah_vr_presenting())
        return;     /* the headset has the picture; the window keeps its last */
    if (!s_win) {
        return;     /* window thread has not made it yet; skip this frame */
    }
    if (s_gpu_present) {
        /* The frame is on the GPU already (dah_gpu_draw_publish): draw it
         * straight to the swapchain, gamma in the shader. */
        if (!dah_gpu_draw_present_ready())
            return;
        static double acq_ms, sub_ms;
        static unsigned long noimg;
        uint64_t t0 = SDL_GetTicksNS(), t1;
        cmd = SDL_AcquireGPUCommandBuffer(s_dev);
        if (!cmd)
            return;
        if (!SDL_AcquireGPUSwapchainTexture(cmd, s_win, &sc, &sc_w, &sc_h) || !sc) {
            SDL_CancelGPUCommandBuffer(cmd);
            noimg++;
            return;
        }
        t1 = SDL_GetTicksNS();
        acq_ms += (double)(t1 - t0) / 1e6;
        DahPresentInfo newest;
        dah_gpu_draw_present_begin(&newest);
        dah_gpu_draw_present(cmd, sc, SDL_GetGPUSwapchainTextureFormat(s_dev, s_win),
                             sc_w ? sc_w : (uint32_t)s_win_w,
                             sc_h ? sc_h : (uint32_t)s_win_h);
        if (!SDL_SubmitGPUCommandBuffer(cmd))
            fprintf(stderr, "[GPU] present submit failed (%s)\n", SDL_GetError());
        sub_ms += (double)(SDL_GetTicksNS() - t1) / 1e6;
        dah_gpu_draw_present_done();
        s_presents++;
        if (s_presents == 1 || (s_presents % 300) == 0) {
            fprintf(stderr, "[GPU] presented %lu frames (from the GPU): per present "
                    "%.2f ms acquiring the swapchain image, %.2f ms recording+submit; "
                    "%lu with no image; %lu flips published\n", s_presents,
                    acq_ms / 300.0, sub_ms / 300.0, noimg, s_published);
            acq_ms = sub_ms = 0;
        }
        return;
    }
    /* One presentation path for both rasterisers: the frame arrives in the
     * snapshot, so the framebuffer texture and upload buffer are always needed. */
    if (!ensure_fb(w, h)) {
        return;
    }
    cmd = SDL_AcquireGPUCommandBuffer(s_dev);
    if (!cmd) {
        return;
    }
    /* Non-blocking on purpose. The blocking SDL_WaitAndAcquireGPUSwapchainTexture
     * deadlocks here: it waits for a free swapchain image, image release needs
     * the compositor, and the compositor needs events pumped -- which only
     * happens further down this same function. Measured: the title ran to 56
     * flips and froze. Skipping a frame when none is free costs nothing. */
    if (!SDL_AcquireGPUSwapchainTexture(cmd, s_win, &sc, &sc_w, &sc_h) || !sc) {
        static int once = 0;
        static unsigned long s_nosc = 0;
        s_nosc++;
        /* Rate-limited, not once-and-done: the first refusal is usually benign
         * (swapchain not ready yet) and the one that matters is the one that
         * says VK_ERROR_DEVICE_LOST, seconds later. */
        if (!once++ || (s_nosc % 120) == 0) {
            int sw = 0, sh = 0;
            SDL_GetWindowSize(s_win, &sw, &sh);
            fprintf(stderr, "[GPU] no swapchain image (#%lu): window %dx%d, error=%s\n",
                    s_nosc, sw, sh, SDL_GetError());
            fflush(stderr);
        }
        SDL_CancelGPUCommandBuffer(cmd);
        return;
    }
    {
        /* Copy out of the snapshot, not guest memory: the rasteriser may be
         * drawing the next frame into that surface right now. The GPU path
         * lands here too -- its frame was downloaded into the snapshot at flip,
         * which is what keeps a single owner of the window. */
        int have = 0;
        pthread_mutex_lock(&s_snap_mu);
        dst = (uint8_t *)SDL_MapGPUTransferBuffer(s_dev, s_up_tb, true);
        if (dst && s_snap && s_snap_w == w && s_snap_h == h) {
            memcpy(dst, s_snap, (size_t)w * h * 4);
            have = 1;
        }
        pthread_mutex_unlock(&s_snap_mu);
        if (!have) {
            if (dst) {
                SDL_UnmapGPUTransferBuffer(s_dev, s_up_tb);
            }
            SDL_CancelGPUCommandBuffer(cmd);
            return;
        }
        SDL_UnmapGPUTransferBuffer(s_dev, s_up_tb);
    }
    {
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_UploadToGPUTexture(cp, &(SDL_GPUTextureTransferInfo){
            .transfer_buffer = s_up_tb, .offset = 0,
            .pixels_per_row = s_fb_w, .rows_per_layer = 0,
        }, &(SDL_GPUTextureRegion){
            .texture = s_fb_tex, .mip_level = 0, .layer = 0,
            .x = 0, .y = 0, .z = 0, .w = w, .h = h, .d = 1,
        }, false);
        SDL_EndGPUCopyPass(cp);
    }
    {
        /* Fit the frame to the window as it is now (resizable), keeping the
         * frame's shape; the bars are cleared to black. */
        Uint32 dw = sc_w ? sc_w : s_win_w, dh = sc_h ? sc_h : s_win_h;
        Uint32 fw = dw, fh = dh;
        if ((uint64_t)dw * h > (uint64_t)dh * w)
            fw = (Uint32)((uint64_t)dh * w / h);
        else
            fh = (Uint32)((uint64_t)dw * h / w);
        SDL_BlitGPUTexture(cmd, &(SDL_GPUBlitInfo){
            .source = { .texture = s_fb_tex, .w = w, .h = h },
            .destination = { .texture = sc, .x = (dw - fw) / 2, .y = (dh - fh) / 2,
                             .w = fw, .h = fh },
            .load_op = SDL_GPU_LOADOP_CLEAR,
            .clear_color = { 0, 0, 0, 1 },
            .filter = (fw == w && fh == h) ? SDL_GPU_FILTER_NEAREST
                                           : SDL_GPU_FILTER_LINEAR,
            .cycle = false,
        });
    }
    if (!SDL_SubmitGPUCommandBuffer(cmd)) {
        fprintf(stderr, "[GPU] present submit failed (%s)\n", SDL_GetError());
        return;
    }
    s_presents++;
    if (s_presents == 1 || (s_presents % 300) == 0) {
        fprintf(stderr, "[GPU] presented %lu frames\n", s_presents);
    }
}

/* The title's gamma ramp (D3DDevice_SetGammaRamp). On the Xbox the ramp is
 * loaded into the video DAC and applied at scanout, after everything the GPU
 * drew, so neither rasteriser sees it -- and on this title it is no identity:
 * it is the warm sunset grade (blue pulled down hardest). Found by its effect:
 * our farm frame had xemu's brightest sky but lifted, blue midtones, the shape
 * of a per-channel gamma curve.
 *
 * Where it lives, read off the recompiled D3DDevice_SetGammaRamp (0x001DA610,
 * XDK 5849): the device pointer is the global at 0x1E8968; two 768-byte
 * ramps (256 red, 256 green, 256 blue) start at device + 0x1E04, 0x300 apart,
 * and device + 0x240C holds the index of the current one. DAH_GAMMA=0 turns it
 * off. Returns 1 and fills lut[3][256] when a ramp is set. */
static int gamma_lut(uint8_t lut[3][256])
{
    static int on = -1;
    uint32_t dev, idx;
    const uint8_t *r;
    if (on < 0)
        on = (int)env_u32("DAH_GAMMA", 1);
    if (!on)
        return 0;
    dev = *(const uint32_t *)GUEST_PTR(0x1E8968u);
    /* The device lives in guest RAM; anything else is not a device. Bounded by
     * the 64 MB of RAM and its contiguous mirror, not by the pointer itself. */
    if (!((dev >= 0x00010000u && dev + 0x2500u < 0x04000000u) ||
          (dev >= 0x80000000u && dev + 0x2500u < 0x84000000u)))
        return 0;
    idx = *(const uint32_t *)GUEST_PTR(dev + 0x240Cu);
    if (idx > 1)
        return 0;
    r = (const uint8_t *)GUEST_PTR(dev + 0x1E04u + idx * 0x300u);
    memcpy(lut, r, 3 * 256);
    {
        static uint32_t last_sig;
        uint32_t sig = 2166136261u;
        int k;
        for (k = 0; k < 768; k++)
            sig = (sig ^ r[k]) * 16777619u;
        if (sig != last_sig) {
            last_sig = sig;
            fprintf(stderr, "[GAMMA] ramp %u at dev 0x%08X: R 0,64,128,192,255 -> "
                    "%u %u %u %u %u  G -> %u %u %u %u %u  B -> %u %u %u %u %u\n",
                    idx, dev, r[0], r[64], r[128], r[192], r[255],
                    r[256], r[320], r[384], r[448], r[511],
                    r[512], r[576], r[640], r[704], r[767]);
        }
    }
    return 1;
}

/* Apply the ramp to the snapshot, as the DAC would at scanout: what is
 * presented and screenshotted, never what the guest reads back (writeback
 * happens before this). Snapshot bytes are B, G, R, X. s_snap_mu held. */
static void gamma_apply_locked(void)
{
    uint8_t lut[3][256];
    size_t i, n;
    int k, ident = 1;
    if (!s_snap || !gamma_lut(lut))
        return;
    for (k = 0; k < 256 && ident; k++)
        ident = lut[0][k] == k && lut[1][k] == k && lut[2][k] == k;
    if (ident)
        return;
    n = (size_t)s_snap_w * s_snap_h;
    for (i = 0; i < n; i++) {
        uint8_t *p = s_snap + i * 4;
        p[0] = lut[2][p[0]];
        p[1] = lut[1][p[1]];
        p[2] = lut[0][p[2]];
    }
}

unsigned long dah_gpu_flips;      /* flips the executor has reached (debug logs) */

static void dah_flip(void)
{
    dah_gpu_flips++;
    /* The executor thread only raises a flag. Window, swapchain and event
     * pumping all live on one thread; presenting from the executor thread
     * stalled the title at 56 flips in D3D_BlockOnTime. But the pixel copy
     * happens here, not there, or it races the rasteriser (see s_snap). */
    uint32_t va = s_cur_va ? s_cur_va : s_fb_va;
    uint32_t w = s_cur_w ? s_cur_w : s_fb_w;
    uint32_t h = s_cur_h ? s_cur_h : s_fb_h;
    uint32_t pitch = s_cur_pitch ? s_cur_pitch : s_fb_pitch;
    uint32_t y;

    /* The title's own scanout choice wins over our guess, when it has made
     * one and it points somewhere plausible. */
    {
        uint32_t fva = 0, fpitch = 0, faa = 0;
        dah_fb_flip_get(&fva, &fpitch, &faa);
        if (fva >= 0x80000000u && fva < 0x8C000000u) {
            va = fva;
            if (fpitch >= 4) {
                pitch = fpitch;
                w = pitch / 4;
            }
            if (faa > 1 && h)
                h /= faa;
            if (!h)
                h = 480;
        }
    }

    if (!s_enabled || s_dead) {
        return;
    }
    {
        static uint32_t last_va, last_w, last_h;
        if (va != last_va || w != last_w || h != last_h) {
            fprintf(stderr, "[GPU] present surface va=0x%08X %ux%u pitch=%u\n",
                    va, w, h, pitch);
            fflush(stderr);
            last_va = va; last_w = w; last_h = h;
        }
    }
    if (dah_gpu_draw_enabled()) {
        /* The frame is on the GPU. Download it into the same snapshot the
         * software rasteriser uses, so the window thread has one presentation
         * path and one owner of the window. Guest memory is not written: the
         * rasteriser may own that surface. */
        uint32_t gw = 0, gh = 0;
        dah_gpu_draw_frame_end();
        if (s_gpu_present) {
            uint8_t lut[3][256];
            int k, ident = 1;
            if (gamma_lut(lut))
                for (k = 0; k < 256 && ident; k++)
                    ident = lut[0][k] == k && lut[1][k] == k && lut[2][k] == k;
            if (dah_gpu_draw_publish(va, ident ? NULL : &lut[0][0])) {
                s_published++;
                s_new_frame = 1;
            }
        }
        /* With no window at all (DAH_GPU_NOWIN: the benchmark and verification
         * runs), only a screenshot or write-back reads the snapshot either. The
         * download box-filters the scaled target on the CPU and waits on a
         * fence; doing it every frame made headless runs measure a cost no
         * player pays (28 vs 52 flips/s at 4x vs 2x, 12-08 profile). */
        if ((s_gpu_present || !window_wanted()) && !s_writeback && !shot_due()) {
            dah_gpu_draw_dump();
            dah_gpu_draw_consume();
            return;                 /* nothing needs the frame on the CPU */
        }
        pthread_mutex_lock(&s_snap_mu);
        dah_gpu_draw_consume();
        if (dah_gpu_draw_download(va, &s_snap, &s_snap_sz, &gw, &gh)) {
            s_snap_w = gw; s_snap_h = gh;
            /* In GPU-draw mode the software rasteriser is idle, so nothing else
             * writes the framebuffer into guest RAM -- and the title reads its
             * own framebuffer back through blits that sample the front-buffer
             * address. Those reads were uploading zeros, which is why the
             * offscreen surfaces stayed empty and everything modulating against
             * them (the Earth's ocean layer) came out zero. Writing the presented
             * frame back gives surface reads the previous completed frame, which
             * is exactly what the CPU path provides.
             * Off by default: this writes into guest memory, which the comment
             * above rightly says the rasteriser may own. */
            if (s_writeback && gw && gh) {
                uint8_t *dst = (uint8_t *)GUEST_PTR(va);
                uint32_t rows = gh < h ? gh : h;
                uint32_t cols = gw < w ? gw : w;
                uint32_t yy;
                for (yy = 0; yy < rows; yy++)
                    memcpy(dst + (size_t)yy * pitch,
                           s_snap + (size_t)yy * gw * 4, (size_t)cols * 4);
                {
                    /* Read the guest memory back and measure it. If it is non-zero
                     * here, the write landed and anything later reading zeros means
                     * the title cleared it before the blit. If it is zero, the write
                     * never reached the page the sampler's upload reads from. */
                    unsigned long sum = 0;
                    uint32_t yy2;
                    for (yy2 = 0; yy2 < rows; yy2 += 8) {
                        const uint32_t *row = (const uint32_t *)(dst + (size_t)yy2 * pitch);
                        uint32_t xx;
                        for (xx = 0; xx < cols; xx += 8)
                            sum += row[xx];
                    }
                    fprintf(stderr, "[GPU] writeback readback sum=%lu (0 means the write did not land)\n",
                            sum);
                }
                {
                    static unsigned long wb_n;
                    wb_n++;
                    if (wb_n <= 2 || (wb_n % 60) == 0)
                        fprintf(stderr,
                            "[GPU] writeback #%lu va=0x%08X %ux%u pitch=%u "
                            "rows=%u cols=%u snap=%ux%u\n",
                            wb_n, va, w, h, pitch, rows, cols, gw, gh);
                }
            }
            dah_gpu_draw_dump();
            gamma_apply_locked();
            shot_maybe_locked();
            s_new_frame = 1;
        }
        pthread_mutex_unlock(&s_snap_mu);
        return;
    }
    pthread_mutex_lock(&s_snap_mu);
    if (s_snap_sz < (size_t)w * h * 4) {
        free(s_snap);
        s_snap = (uint8_t *)malloc((size_t)w * h * 4);
        s_snap_sz = s_snap ? (size_t)w * h * 4 : 0;
        s_snap_w = s_snap_h = 0;
    }
    if (s_snap) {
        const uint8_t *src = (const uint8_t *)GUEST_PTR(va);
        for (y = 0; y < h; y++) {
            memcpy(s_snap + (size_t)y * w * 4, src + (size_t)y * pitch,
                   (size_t)w * 4);
        }
        s_snap_w = w;
        s_snap_h = h;
        gamma_apply_locked();
        shot_maybe_locked();
        s_new_frame = 1;
    }
    pthread_mutex_unlock(&s_snap_mu);
}

/* No window (DAH_GPU_NOWIN=1, headless runs): scripted keys still need
 * applying, and the window thread is what normally does it. */
static void *keys_thread(void *arg)
{
    (void)arg;
    keys_load();
    if (!s_nkeys)
        return NULL;
    for (;;) {
        keys_apply((unsigned long)SDL_GetTicks());
        SDL_Delay(8);
    }
    return NULL;
}

static const Nv2aBackend dah_backend = {
    .clear = dah_clear,
    .draw = NULL,     /* CPU rasteriser keeps drawing -- see file header */
    .flip = dah_flip,
};

/* Registering .draw is all-or-nothing in the executor: it stops rasterising
 * itself for every batch. So it is a separate registration, chosen at start-up,
 * rather than a switch checked per batch. */
static const Nv2aBackend dah_backend_gpu = {
    .clear   = dah_clear,
    .accepts = dah_gpu_draw_accepts,
    .draw    = dah_gpu_draw,
    .draw_program = dah_gpu_draw_program,
    .flip    = dah_flip,
};

/* ---- the main thread ------------------------------------------------
 *
 * macOS lets only the process's main thread create windows, initialise SDL's
 * video and pump events (docs/macos-build-plan.md, phase 3). So with a window
 * the shape is the toolkit's xbox_HostWindowMain, for SDL3:
 *
 *   main thread        SDL init, the window, the event loop, the presents
 *   guest-main thread  the boot sequence (WinMain) and the recompiled code
 *
 * The order of events is kept as it was, only the thread changes. The guest
 * boots as before; once the memory layout is mapped it asks the main thread
 * to start SDL's audio and gamepad subsystems (steps 1 -> 2,
 * dah_gpu_sdl3_after_layout); in dah_gpu_sdl3_start it asks for the GPU
 * device (3 -> 4), then hands over the window loop (5). Nothing SDL loads
 * may arrive before the layout: a library mapped first took the host range
 * the contiguous window needs, and the guest's first touch of 0x8001003C
 * faulted (it did, in the first try of this, which started audio up front).
 * Steps only go up, so a skipped one cannot leave either side waiting.
 *
 * Linux and macOS take the same path, so Linux exercises it every run. */
static int s_main_owned;
static pthread_mutex_t s_mt_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_mt_cv = PTHREAD_COND_INITIALIZER;
static int s_mt_step;
static int (*s_guest_main)(void);

static void mt_set(int step)
{
    pthread_mutex_lock(&s_mt_mu);
    if (step > s_mt_step)
        s_mt_step = step;
    pthread_cond_broadcast(&s_mt_cv);
    pthread_mutex_unlock(&s_mt_mu);
}

static void mt_wait(int step)
{
    pthread_mutex_lock(&s_mt_mu);
    while (s_mt_step < step)
        pthread_cond_wait(&s_mt_cv, &s_mt_mu);
    pthread_mutex_unlock(&s_mt_mu);
}

/* The window path, decided exactly as dah_gpu_sdl3_start decides it. */
static int window_wanted(void)
{
    const char *e = getenv("DAH_GPU_SDL3");
    return e && e[0] && e[0] != '0' && !env_u32("DAH_GPU_NOWIN", 0);
}

#if !defined(_WIN32)
static void *guest_main_thread(void *arg)
{
    (void)arg;
    const int code = s_guest_main();
    if (s_xr) {                 /* a runtime's threads do not survive a normal exit */
        fflush(NULL);
        _exit(code);
    }
    exit(code);                 /* the guest returning ends the process, as before */
    return NULL;
}
#endif

int dah_gpu_sdl3_run_main(int (*guest_main)(void))
{
#if defined(_WIN32)
    /* A Win32 window may live on any thread: nothing to move. */
    return guest_main();
#else
    pthread_attr_t attr;
    pthread_t th;
    struct rlimit rl;
    size_t stack = (size_t)64 << 20;
    int rc;

    if (!window_wanted())
        return guest_main();
    /* The guest's stack is now a mapping made before the memory layout, and
     * Linux places it top-down -- in the host range the contiguous window
     * (guest 0x80000000) needs: "WARNING: contiguous window ... failed", then a
     * fault on 0x8001003C. The main thread's stack never sat there. Holding the
     * whole 4 GB guest window first (RECOMP_EXT_VMA) leaves nothing in the
     * way; the toolkit's own window path, which has this same shape, does
     * the same (main.c, the RECOMP_FB_WINDOW note). An explicit setting wins. */
    if (!getenv("RECOMP_EXT_VMA"))
        setenv("RECOMP_EXT_VMA", "1", 1);

    /* At least the main thread's stack, which the guest had until now. */
    if (getrlimit(RLIMIT_STACK, &rl) == 0 && rl.rlim_cur != RLIM_INFINITY &&
        rl.rlim_cur > stack)
        stack = (size_t)rl.rlim_cur;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, stack);
#if defined(__APPLE__)
    {   /* Same scheduling class as the main thread: not the efficiency cores. */
        qos_class_t qos;
        int rel;
        if (pthread_get_qos_class_np(pthread_self(), &qos, &rel) == 0 &&
            qos != QOS_CLASS_UNSPECIFIED)
            pthread_attr_set_qos_class_np(&attr, qos, rel);
    }
#endif
    s_guest_main = guest_main;
    s_main_owned = 1;
    rc = pthread_create(&th, &attr, guest_main_thread, NULL);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        s_main_owned = 0;
        fprintf(stderr, "[GPU] could not start the guest thread; window on its own thread\n");
        return guest_main();
    }
    pthread_detach(th);
    fprintf(stderr, "[GPU] main thread owns the window; the guest runs on a thread"
            " (%zu MB stack)\n", stack >> 20);

    mt_wait(1);
    /* Audio and gamepads here, so the toolkit's own init calls on the guest
     * thread find them running instead of starting a subsystem off the main
     * thread. SDL's signal handlers stay off, as the toolkit's input asks. */
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO | SDL_INIT_GAMEPAD))
        fprintf(stderr, "[GPU] SDL audio/gamepad init on the main thread failed (%s)\n",
                SDL_GetError());
    mt_set(2);
    mt_wait(3);
    gpu_init();               /* the result is cached; the guest reads it */
    mt_set(4);
    mt_wait(5);
    win_thread(NULL);
    /* Only reached if the window could not be made: the guest keeps running
     * (as it did when the window thread gave up), and returning from main
     * would end the process. */
    for (;;)
        SDL_Delay(1000);
#endif
}

/* From WinMain, right after the memory layout is mapped. */
void dah_gpu_sdl3_after_layout(void)
{
    if (s_main_owned) {
        mt_set(1);
        mt_wait(2);
    }
}

void dah_gpu_sdl3_start(void)
{
    const char *e = getenv("DAH_GPU_SDL3");
    if (!e || e[0] == '0' || e[0] == 0) {
        return;
    }
    s_enabled = 1;
    s_t0 = now_s();
    shots_load();
    if (s_main_owned) {
        mt_set(3);            /* the main thread creates the GPU device */
        mt_wait(4);
    }
    if (env_u32("DAH_GPU_DRAW", 0) && gpu_init()) {
        /* Video is up: the display may choose the default internal resolution
         * (src/dah_settings.c) before the draw path reads it. */
        extern void dah_settings_display(int height);
        SDL_DisplayID d = SDL_GetPrimaryDisplay();
        const SDL_DisplayMode *m = d ? SDL_GetDesktopDisplayMode(d) : NULL;
        if (m)
            dah_settings_display((int)(m->h * (m->pixel_density > 0 ? m->pixel_density : 1.0f) + 0.5f));
    }
    if (env_u32("DAH_GPU_DRAW", 0) && gpu_init() && dah_gpu_draw_init(s_dev)) {
        s_writeback = env_u32("DAH_GPU_WRITEBACK", 0);
        s_gpu_present = !env_u32("DAH_GPU_NOWIN", 0) && env_u32("DAH_GPU_PRESENT", 1);
        if (s_xr && dah_vr_present_start(s_dev))
            s_gpu_present = 1;
        fprintf(stderr, "[GPU] window shows frames %s (DAH_GPU_PRESENT)\n",
                s_gpu_present ? "straight from the GPU" : "from a CPU snapshot");
        nv2a_backend_register(&dah_backend_gpu);
        fprintf(stderr, "[GPU] SDL3 back end registered (GPU rasterisation)\n");
    } else {
        nv2a_backend_register(&dah_backend);
        fprintf(stderr, "[GPU] SDL3 back end registered (clears only)\n");
    }
    if (!env_u32("DAH_GPU_NOWIN", 0)) {
        pthread_t th;
        if (s_main_owned)
            mt_set(5);        /* the main thread runs the window loop */
        else if (pthread_create(&th, NULL, win_thread, NULL) == 0) {
            pthread_detach(th);
        }
    } else {
        pthread_t th;
        gpu_init();     /* SDL's clock for the key times, as in the window */
        if (pthread_create(&th, NULL, keys_thread, NULL) == 0) {
            pthread_detach(th);
        }
    }
}
