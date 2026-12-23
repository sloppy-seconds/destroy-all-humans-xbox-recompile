/*
 * src/dah_xr.c alone against a real OpenXR runtime, with no game: the session must reach
 * FOCUSED, the runtime must accept the frames, the head must move, the two eyes must differ,
 * and every change between eyes and panel must be accepted. Monado's simulated headset is
 * enough:
 *
 *   XR_RUNTIME_JSON=.../openxr_monado.json XRT_COMPOSITOR_NULL=1 SIMULATED_ENABLE=1 \
 *   SIMULATED_LEFT=wmr SIMULATED_RIGHT=wmr LD_LIBRARY_PATH=<loader> dah_xr_session_test 600
 *
 * Each 40 frames another way of showing things: both layers, fresh; eyes only, from a pose two
 * frames old, new every third frame and repeated between (as with a 30 fps game); panel only;
 * nothing. The eyes hold a wall 2 m ahead, 2 m wide, placed by projecting its corners through
 * from_camera. A second thread submits work to the same queue throughout, as the game's does.
 * The scale of 1 unit a metre is this test's own; it says nothing about the game.
 */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <SDL3/SDL.h>
#include "dah_xr.h"
#include "dah_xr_gpu.h"

static SDL_GPUDevice *dev;
static volatile int stop;
static unsigned long side_submits;

static SDL_GPUTexture *target(uint32_t w, uint32_t h, SDL_GPUTextureFormat f)
{
    return SDL_CreateGPUTexture(dev, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D, .format = f, .usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
        .width = w, .height = h, .layer_count_or_depth = 1, .num_levels = 1 });
}

static void clear(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *t, float r, float g, float b)
{
    SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &(SDL_GPUColorTargetInfo){
        .texture = t, .clear_color = { r, g, b, 1 }, .load_op = SDL_GPU_LOADOP_CLEAR,
        .store_op = SDL_GPU_STOREOP_STORE }, 1, NULL));
}

static void *side(void *arg)
{
    SDL_GPUTexture *t = target(64, 64, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM);
    (void)arg;
    while (!stop) {
        SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(dev);
        clear(cmd, t, 1, 0, 0);
        SDL_SubmitGPUCommandBuffer(cmd);
        side_submits++;
        SDL_DelayNS(200000);
    }
    SDL_ReleaseGPUTexture(dev, t);
    return NULL;
}

/* A corner of the wall in pixels of the eye's picture. */
static void corner(const DahXrFrame *f, int eye, float x, float y, float z, float *px, float *py)
{
    const DahVrEye *e = &f->eye[eye];
    const float *m = e->from_camera;
    float v[3];
    int j;
    for (j = 0; j < 3; j++)
        v[j] = x * m[j] + y * m[4 + j] + z * m[8 + j] + m[12 + j];
    *px = (-v[0] / v[2] - e->tan_left) / (e->tan_right - e->tan_left) * f->eye_w;
    *py = (e->tan_up - v[1] / v[2]) / (e->tan_up - e->tan_down) * f->eye_h;
}

static void draw_eye(SDL_GPUCommandBuffer *cmd, const DahXrFrame *f, int eye, SDL_GPUTexture *t,
                     SDL_GPUTexture *wall, int say)
{
    float x0, y0, x1, y1;
    SDL_GPUCopyPass *cp;
    corner(f, eye, 1, 1, 2, &x0, &y0);              /* upper left: game x is left */
    corner(f, eye, -1, -1, 2, &x1, &y1);
    if (say)
        printf("eye %d: wall from %.1f,%.1f to %.1f,%.1f px\n", eye, x0, y0, x1, y1);
    x0 = SDL_clamp(x0, 0, f->eye_w - 1); x1 = SDL_clamp(x1, x0 + 1, f->eye_w);
    y0 = SDL_clamp(y0, 0, f->eye_h - 1); y1 = SDL_clamp(y1, y0 + 1, f->eye_h);
    clear(cmd, t, 0.1f, 0.1f, 0.3f);
    cp = SDL_BeginGPUCopyPass(cmd);
    SDL_CopyGPUTextureToTexture(cp, &(SDL_GPUTextureLocation){ .texture = wall },
        &(SDL_GPUTextureLocation){ .texture = t, .x = (Uint32)x0, .y = (Uint32)y0 },
        (Uint32)x1 - (Uint32)x0, (Uint32)y1 - (Uint32)y0, 1, false);
    SDL_EndGPUCopyPass(cp);
}

int main(int argc, char **argv)
{
    unsigned long want = argc > 1 ? strtoul(argv[1], NULL, 0) : 300;
    unsigned long n = 0, rendered = 0, wrong = 0, by_mode[4] = { 0 }, repeats = 0, late = 0;
    SDL_GPUTexture *eye[2] = { 0 }, *wall = NULL, *panel = NULL;
    float lo[3] = { 9, 9, 9 }, hi[3] = { -9, -9, -9 }, ipd_lo = 9, ipd_hi = 0;
    int focused = 0, touched = 0, stale_refused = -1, i;
    DahXrFrame old[3] = { 0 }, first = { 0 };
    uint32_t oldest = 0;
    int64_t period = 0;
    Uint64 t0, limit;
    pthread_t th;

    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if (!SDL_Init(SDL_INIT_VIDEO) || !(dev = dah_xr_create_device()) || !dah_xr_start(dev)) {
        printf("RESULT no session\n");
        return 2;
    }
    if (!getenv("DAH_XR_SCALE"))
        dah_xr_set_scale(1.0f);
    pthread_create(&th, NULL, side, NULL);
    t0 = SDL_GetTicks();
    limit = t0 + 20000 + want * 50;
    while (n < want && SDL_GetTicks() < limit && dah_xr_state() != DAH_XR_ENDED) {
        SDL_GPUCommandBuffer *cmd = NULL;
        DahTouchState ts;
        DahXrFrame f;
        int mode = (int)(rendered / 40 % 4), expect = 0, got;

        if (!dah_xr_frame_begin(&f))
            continue;
        n++;
        focused |= dah_xr_state() == DAH_XR_FOCUSED;
        dah_xr_touch(&ts);
        touched |= ts.connected;
        dah_xr_rumble((float)(n / 50 % 2), 0.5f);
        if (n == want / 2)
            dah_xr_recentre();
        if (f.render && f.eyes) {
            float d[3], ipd = 0;
            period = f.period_ns;
            if (!wall) {
                for (i = 0; i < 2; i++) eye[i] = target(f.eye_w, f.eye_h, f.format);
                wall = target(f.eye_w, f.eye_h, f.format);
                panel = target(320, 240, f.format);
                printf("tan l r u d: left eye %.3f %.3f %.3f %.3f, right eye %.3f %.3f %.3f %.3f\n",
                       f.eye[0].tan_left, f.eye[0].tan_right, f.eye[0].tan_up, f.eye[0].tan_down,
                       f.eye[1].tan_left, f.eye[1].tan_right, f.eye[1].tan_up, f.eye[1].tan_down);
            }
            cmd = SDL_AcquireGPUCommandBuffer(dev);
            clear(cmd, wall, 0.1f, 0.8f, 0.2f);
            if (mode == 0 || (mode == 1 && rendered % 3 == 0)) {
                const DahXrFrame *from = mode == 1 && old[1].pose_id ? &old[1] : &f;
                for (i = 0; i < 2; i++) {
                    draw_eye(cmd, from, i, eye[i], wall, rendered == 0);
                    dah_xr_put_eye(cmd, i, eye[i], from->pose_id);
                }
                late += from != &f;
                expect |= 1;
            } else if (mode == 1 && rendered % 40 == 20) {
                /* A pose nobody has: refused, and the last pair stays up. */
                uint32_t no = f.pose_id > DAH_XR_POSES ? f.pose_id - DAH_XR_POSES : f.pose_id + 1;
                stale_refused = !dah_xr_put_eye(cmd, 0, eye[0], no) && !dah_xr_put_eye(cmd, 1, eye[1], no);
                expect |= 1;
            } else if (mode == 1 && rendered % 40 == 22 && old[0].pose_id) {
                /* The game stood still for a second: its pose is kept. */
                const DahXrFrame *from = first.pose_id && f.pose_id - first.pose_id < DAH_XR_POSES
                                         ? &first : &old[2];
                for (i = 0; i < 2; i++) {
                    draw_eye(cmd, from, i, eye[i], wall, 0);
                    if (!dah_xr_put_eye(cmd, i, eye[i], from->pose_id)) wrong++;
                }
                oldest = SDL_max(oldest, f.pose_id - from->pose_id);
                expect |= 1;
            } else if (mode == 1) {
                for (i = 0; i < 2; i++)
                    dah_xr_put_eye(NULL, i, NULL, 0);
                repeats++;
                expect |= 1;
            }
            if (mode == 0 || mode == 2) {
                if (rendered % 3 == 0 || rendered < 3) {
                    clear(cmd, panel, 0.8f, 0.2f, (float)(n % 60) / 60);
                    dah_xr_put_panel(cmd, panel, 320, 240, 1);
                } else
                    dah_xr_put_panel(NULL, NULL, 0, 0, 1);
                expect |= 2;
            }
            for (i = 0; i < 3; i++) {
                float a = f.eye[0].from_camera[12 + i], b = f.eye[1].from_camera[12 + i];
                d[i] = (a + b) / 2;
                lo[i] = SDL_min(lo[i], d[i]); hi[i] = SDL_max(hi[i], d[i]);
                ipd += (a - b) * (a - b);
            }
            ipd = sqrtf(ipd);
            ipd_lo = SDL_min(ipd_lo, ipd); ipd_hi = SDL_max(ipd_hi, ipd);
            if (!first.pose_id) first = f;
            old[2] = old[1]; old[1] = old[0]; old[0] = f;
            rendered++;
        }
        got = dah_xr_frame_end(cmd);
        by_mode[got]++;
        if (got != expect && wrong++ < 5)
            printf("frame %lu mode %d: wanted layers %d, runtime took %d\n", n, mode, expect, got);
    }
    printf("RESULT %lu frames (%lu rendered) in %.1f s, headset period %.2f ms; focused %d; "
           "controllers %d; other thread's submits %lu\n", n, rendered,
           (SDL_GetTicks() - t0) / 1000.0, period / 1e6, focused, touched, side_submits);
    printf("RESULT layers taken: none %lu, eyes %lu, panel %lu, both %lu; %lu not as asked; "
           "%lu eye pairs from an old pose (oldest %u frames), %lu repeated; unknown pose refused %d\n",
           by_mode[0], by_mode[1], by_mode[2], by_mode[3], wrong, late, oldest, repeats, stale_refused);
    printf("RESULT head range in units: x %.3f y %.3f z %.3f; between the eyes %.4f..%.4f\n",
           hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], ipd_lo, ipd_hi);
    stop = 1;
    pthread_join(th, NULL);
    dah_xr_stop();
    SDL_ReleaseGPUTexture(dev, eye[0]);
    SDL_ReleaseGPUTexture(dev, eye[1]);
    SDL_ReleaseGPUTexture(dev, wall);
    SDL_ReleaseGPUTexture(dev, panel);
    SDL_DestroyGPUDevice(dev);
    dah_xr_quit();
    printf("RESULT clean end\n");
    return !(focused && rendered && !wrong && stale_refused != 0 && hi[0] - lo[0] > 0.001f && ipd_lo > 0.01f);
}
