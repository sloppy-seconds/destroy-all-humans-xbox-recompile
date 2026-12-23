/*
 * OpenXR for the VR mode (issue 061): the session on the game's own GPU device, head pose and
 * eye frusta (dah_vr.h), the pictures handed to the headset, the Touch controllers.
 *
 * Off unless DAH_XR=1. Built for real only with -DDAH_SDL3_XR=ON (DAH_HAVE_XR); otherwise, and
 * when no runtime or headset answers, dah_xr_create_device returns NULL after one log line and
 * the game runs flat.
 *
 * One thread, the "XR thread", calls dah_xr_start and everything marked [XR]. In each frame:
 *
 *     DahXrFrame f;
 *     if (!dah_xr_frame_begin(&f)) continue;          // blocks to the headset's pace
 *     if (f.render) {
 *         cmd = SDL_AcquireGPUCommandBuffer(dev);
 *         ... draw eye 0 and 1 into your own textures, f.eye_w x f.eye_h, f.format,
 *             from f.eye[i], when f.eyes ...
 *         dah_xr_put_eye(cmd, 0, tex0, f.pose_id); dah_xr_put_eye(cmd, 1, tex1, f.pose_id);
 *         dah_xr_put_panel(cmd, tex, w, h, 0);        // and/or a flat picture
 *     }
 *     dah_xr_frame_end(cmd);                          // submits cmd; always call it
 *
 * A picture may be shown in a later frame than the one whose eye[] it was drawn from: keep
 * that frame's pose_id with it. With no new picture, put the last pair again (src NULL): the
 * runtime turns it to where the head is now. Each frame is free to show eyes, panel, both or
 * neither, whatever the one before did.
 *
 * The GPU queue: OpenXR forbids any other use of it during several of its calls, and SDL's own
 * lock is private. Every file that submits work, on any thread, includes dah_xr_gpu.h, which
 * routes those SDL calls through one lock (no cost when the VR mode is off).
 */
#ifndef DAH_XR_H
#define DAH_XR_H

#include <stdint.h>
#include <SDL3/SDL_gpu.h>
#include "dah_vr.h"

typedef enum {
    DAH_XR_OFF,          /* not asked for, or not available: play flat */
    DAH_XR_IDLE,         /* session exists; nothing shown (headset off, or starting) */
    DAH_XR_HIDDEN,       /* running, not visible */
    DAH_XR_VISIBLE,      /* visible without input: the headset's own menu is open */
    DAH_XR_FOCUSED,      /* playing */
    DAH_XR_ENDED         /* the user closed it, or the runtime went away: over for good */
} DahXrState;

typedef struct {
    int      render;             /* draw this time; 0 = just call dah_xr_frame_end */
    int      eyes;               /* eye[] is good: tracked, and the scale is known */
    uint32_t pose_id;            /* names eye[] for dah_xr_put_eye; 0 when !eyes */
    DahVrEye eye[2];             /* left, right */
    uint32_t eye_w, eye_h;       /* size of the pictures dah_xr_put_eye takes */
    SDL_GPUTextureFormat format; /* and the format of those and the panel's: a UNORM one,
                                  * holding ordinary display (sRGB-encoded) colours */
    int64_t  display_ns;         /* when this frame will be seen, on the runtime's clock */
    int64_t  period_ns;          /* one headset frame */
} DahXrFrame;

int  dah_xr_wanted(void);        /* DAH_XR=1 */

/* In place of SDL_CreateGPUDevice: the runtime picks the GPU and creates the Vulkan device.
 * NULL: no VR this run (one line logged); create the ordinary device. */
SDL_GPUDevice *dah_xr_create_device(void);
int  dah_xr_start(SDL_GPUDevice *dev);     /* [XR] 1: session made. Call once, before the loop */
int  dah_xr_frame_begin(DahXrFrame *f);    /* [XR] 0: no frame now (it has waited a little) */
/* [XR] Record the copy of a picture. The texture needs no special usage flags; it must stay
 * unchanged until dah_xr_frame_end. 0 on failure (the layer is left out of this frame).
 * pose_id: the frame whose eye[] the picture was drawn from, one of the last DAH_XR_POSES;
 * the same for both eyes. That is over ten seconds: the game may stop for a level load, and a
 * picture of any age is right once the runtime has turned it. An id that is not there gives 0
 * and shows the last pair instead, so the headset never blinks. src NULL shows this eye's last
 * picture again, at the pose it had: pose_id is then that picture's, or 0 for "whatever it
 * was". */
#define DAH_XR_POSES 1024
int  dah_xr_put_eye(SDL_GPUCommandBuffer *cmd, int eye, SDL_GPUTexture *src, uint32_t pose_id);
/* [XR] src NULL shows the previous panel picture again. alpha: the panel is drawn over the
 * eyes with the picture's alpha (not premultiplied); 0: opaque. */
int  dah_xr_put_panel(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *src, uint32_t w, uint32_t h,
                      int alpha);
/* [XR] cmd may be NULL. Returns what the runtime accepted: 1 eyes, 2 panel, 3 both, 0 none. */
int  dah_xr_frame_end(SDL_GPUCommandBuffer *cmd);
void dah_xr_stop(void);          /* [XR] end the session and free everything of it */
/* After SDL_DestroyGPUDevice: the OpenXR instance, which SDL leaves to us. Needed before a
 * normal exit() only (a runtime's own threads may otherwise outlive the driver: Monado
 * crashed so in 5 exits of 24); the game leaves by _exit. */
void dah_xr_quit(void);

/* Any thread. */
DahXrState dah_xr_state(void);
void dah_xr_recentre(void);      /* the way the head points at the next frame becomes ahead */
void dah_xr_set_scale(float units_per_metre);  /* also DAH_XR_SCALE. No default: until it is
                                                * set, f.eyes stays 0 and only the panel works */
void dah_xr_touch(DahTouchState *out);    /* as last read; all zero unless DAH_XR_FOCUSED */
void dah_xr_rumble(float left, float right);   /* 0..1, held until changed */

#endif
