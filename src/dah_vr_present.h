#ifndef DAH_VR_PRESENT_H
#define DAH_VR_PRESENT_H

#include <stdint.h>
#include <SDL3/SDL_gpu.h>

/* The headset's thread (dah_vr_present.c). While it presents, the window does not. */
int dah_vr_present_start(SDL_GPUDevice *dev);
int dah_vr_presenting(void);

/* Of src/dah_gpu_draw.c, for the one thread that presents. begin holds the newest finished frame
 * until dah_gpu_draw_present_done; 0: there is none yet. */
typedef struct {
    int      eyes;              /* two pictures, drawn for pose_id */
    uint32_t pose_id;
    uint32_t w, h;              /* of one picture */
} DahPresentInfo;
int  dah_gpu_draw_present_begin(DahPresentInfo *info);
int  dah_gpu_draw_present_eye(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target,
                              SDL_GPUTextureFormat fmt, uint32_t w, uint32_t h, int eye);
int  dah_gpu_draw_present(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *swap,
                          SDL_GPUTextureFormat fmt, uint32_t dw, uint32_t dh);
void dah_gpu_draw_present_done(void);

#endif
