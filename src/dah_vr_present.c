/*
 * VR: the game's finished pictures to the headset (DAH_XR=1).
 *
 * The game draws at its own 30 frames a second on the executor thread; the headset wants a
 * frame every 11 to 14 ms. A thread of its own keeps the headset's pace here. Each time round
 * it hands the renderer the newest head pose for the game's next frame, and gives the headset
 * the newest finished pair of pictures with the pose THAT pair was drawn for, so that the
 * runtime can turn it to where the head is now. Frames with nothing of the world in them
 * (movies, loading) go on a flat panel instead.
 */
#include "dah_vr_present.h"

#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dah_vr_input.h"
#include "dah_vr_view.h"
#include "dah_xr.h"
#include "dah_xr_gpu.h"

static SDL_GPUDevice *s_dev;

typedef struct { SDL_GPUTexture *t; uint32_t w, h; } Picture;

static int picture_size(Picture *p, uint32_t w, uint32_t h, SDL_GPUTextureFormat format)
{
    if (p->t && p->w == w && p->h == h)
        return 1;
    if (p->t)
        SDL_ReleaseGPUTexture(s_dev, p->t);      /* SDL waits for the GPU to finish with it */
    p->t = SDL_CreateGPUTexture(s_dev, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D, .format = format,
        .usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = w, .height = h, .layer_count_or_depth = 1, .num_levels = 1,
        .sample_count = SDL_GPU_SAMPLECOUNT_1 });
    p->w = w; p->h = h;
    if (!p->t)
        fprintf(stderr, "[VR] a %ux%u picture for the headset failed: %s\n", w, h, SDL_GetError());
    return p->t != NULL;
}

/* The controllers for the game, which looks 30 times a second: a press shorter than that counts. */
static pthread_mutex_t s_touch_mu = PTHREAD_MUTEX_INITIALIZER;
static unsigned s_pressed;
static uint64_t s_pressed_at;

static void touch_gather(void)
{
    DahTouchState t;
    dah_xr_touch(&t);
    pthread_mutex_lock(&s_touch_mu);
    if (SDL_GetTicks() - s_pressed_at > 200)
        s_pressed = 0;                  /* the game was not looking (a level load) */
    if (t.buttons)
        s_pressed_at = SDL_GetTicks();
    s_pressed |= t.buttons;
    pthread_mutex_unlock(&s_touch_mu);
}

static void touch_for_game(DahTouchState *out, void *unused)
{
    (void)unused;
    dah_xr_touch(out);
    pthread_mutex_lock(&s_touch_mu);
    out->buttons |= s_pressed;
    s_pressed = 0;
    pthread_mutex_unlock(&s_touch_mu);
}

static void *xr_thread(void *unused)
{
    static Picture eye[2], panel;
    unsigned long frames = 0, pairs = 0, panels = 0, shown = 0;
    int eyes_up = 0;                    /* what the headset last got: eyes or the panel */
    int menu_up = 0, asleep = 0, lost = 0;
    uint64_t t0;

    (void)unused;
    /* One unit of the game is a metre: the farm's script sets gravity to 9.81. */
    if (!getenv("DAH_XR_SCALE"))
        dah_xr_set_scale(1.0f);
    if (!dah_xr_start(s_dev))
        return NULL;
    if (!getenv("DAH_VR_TOUCH"))
        dah_vr_set_touch_provider(touch_for_game, NULL);
    t0 = SDL_GetTicks();
    while (dah_xr_state() != DAH_XR_ENDED) {
        SDL_GPUCommandBuffer *cmd = NULL;
        uint16_t low, high;
        DahPresentInfo p;
        DahXrFrame f;

        if (dah_vr_take_recentre())
            dah_xr_recentre();
        dah_vr_get_motors(&low, &high);
        dah_xr_rumble((float)low / 65535.0f, (float)high / 65535.0f);
        if (!dah_xr_frame_begin(&f)) {
            if (++asleep == 20)         /* the headset is off: the window has the game, flat */
                dah_vr_set_eyes(NULL, 0);
            continue;
        }
        asleep = 0;
        touch_gather();
        /* Tracking lost for a moment: the last place will do rather than a jump to the panel. */
        if (f.eyes || ++lost > 72)
            dah_vr_set_eyes(f.eyes ? f.eye : NULL, f.pose_id);
        if (f.eyes)
            lost = 0;
        if (!f.render) {
            dah_xr_frame_end(NULL);
            continue;
        }
        if (dah_gpu_draw_present_begin(&p) && p.serial != shown
            && (cmd = SDL_AcquireGPUCommandBuffer(s_dev)) != NULL) {
            shown = p.serial;
            if ((eyes_up = p.eyes)) {
                for (int i = 0; i < 2; i++)
                    if (picture_size(&eye[i], f.eye_w, f.eye_h, f.format)) {
                        dah_gpu_draw_present_eye(cmd, eye[i].t, f.format, f.eye_w, f.eye_h, i);
                        dah_xr_put_eye(cmd, i, eye[i].t, p.pose_id);
                    }
                pairs++;
                menu_up = picture_size(&panel, p.w, p.h, f.format)
                          && dah_gpu_draw_present_menu(cmd, panel.t, f.format, p.w, p.h);
                if (menu_up)
                    dah_xr_put_panel(cmd, panel.t, p.w, p.h, 1);
            } else if (picture_size(&panel, p.w, p.h, f.format)) {
                dah_gpu_draw_present(cmd, panel.t, f.format, p.w, p.h);
                dah_xr_put_panel(cmd, panel.t, p.w, p.h, 0);
                panels++;
            }
        } else if (shown) {             /* the last pictures again, where they belong */
            if (eyes_up)
                for (int i = 0; i < 2; i++)
                    dah_xr_put_eye(NULL, i, NULL, 0);
            if (!eyes_up || menu_up)
                dah_xr_put_panel(NULL, NULL, 0, 0, eyes_up);
        }
        dah_xr_frame_end(cmd);
        dah_gpu_draw_present_done();
        if (++frames % 1000 == 0)
            fprintf(stderr, "[VR] headset: %lu frames, %.1f a second; from the game %lu pairs, "
                            "%lu flat\n", frames,
                    1000.0 * (double)frames / (double)(SDL_GetTicks() - t0), pairs, panels);
    }
    dah_vr_set_eyes(NULL, 0);
    dah_xr_stop();
    return NULL;
}

int dah_vr_present_start(SDL_GPUDevice *dev)
{
    pthread_t th;

    s_dev = dev;
    if (pthread_create(&th, NULL, xr_thread, NULL))
        return 0;
    pthread_detach(th);
    return 1;
}

int dah_vr_presenting(void)
{
    const DahXrState now = dah_xr_state();
    return s_dev && now > DAH_XR_IDLE && now < DAH_XR_ENDED;
}
