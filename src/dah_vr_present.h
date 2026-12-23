#ifndef DAH_VR_PRESENT_H
#define DAH_VR_PRESENT_H

#include <stdint.h>
#include <SDL3/SDL_gpu.h>

/* The headset's thread (dah_vr_present.c). While it presents, the window does not. */
int dah_vr_present_start(SDL_GPUDevice *dev);
int dah_vr_presenting(void);

/* Of src/dah_gpu_draw.c, for a thread that presents: one at a time. begin holds the newest
 * finished frame until dah_gpu_draw_present_done, which must always follow; 0: none yet. */
typedef struct {
    int      eyes;              /* two pictures, drawn for pose_id */
    uint32_t pose_id;
    uint32_t w, h;              /* of one picture */
    unsigned long serial;       /* another number for every frame */
} DahPresentInfo;
int  dah_gpu_draw_present_begin(DahPresentInfo *info);
int  dah_gpu_draw_present_eye(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target,
                              SDL_GPUTextureFormat fmt, uint32_t w, uint32_t h, int eye);
int  dah_gpu_draw_present_menu(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target,
                               SDL_GPUTextureFormat fmt, uint32_t w, uint32_t h);
int  dah_gpu_draw_present(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *swap,
                          SDL_GPUTextureFormat fmt, uint32_t dw, uint32_t dh);
void dah_gpu_draw_present_done(void);

#endif
