/*
 * Gathering a frame's draws into few render passes (DAH_GPU_GATHER).
 *
 * dah_gpu_draw.c gives every batch its own command buffer, render pass and submit. Here the
 * batches are kept as a list and handed to the GPU together: one upload of all their vertices,
 * then one pass for each run of batches into the same target. A GPU that works in tiles (every
 * headset's) loads and stores the whole target around each pass, so there passes are what counts.
 *
 * With two eyes each has a list of its own. The right eye's targets are never read by the left
 * eye's batches or the other way round, so one list can be played after the other, and the
 * switching between eyes at every batch goes away.
 *
 * Executor thread only.
 */
#ifndef DAH_GPU_GATHER_H
#define DAH_GPU_GATHER_H

#include <SDL3/SDL_gpu.h>
#include <stddef.h>
#include <stdint.h>

typedef struct GatherDraw {
    SDL_GPUGraphicsPipeline *pipeline;      /* NULL: nothing to draw, the pass's clear is all */
    SDL_GPUTextureSamplerBinding texture[4];
    int textures;
    SDL_GPUViewport viewport;
    SDL_Rect scissor;
    SDL_FColor blend_constants;
    int has_blend_constants, has_stencil_ref, indexed;
    uint8_t stencil_ref;
    uint32_t vertices, indices;             /* from gather_put; ignored without has_vertices */
    int has_vertices;
    uint32_t count;
    const void *vertex_uniform, *fragment_uniform;      /* copied; NULL for none */
    uint32_t vertex_uniform_size, fragment_uniform_size;
} GatherDraw;

/* Put `size` bytes in the buffer of vertices (or indices) and give their offset. May flush
 * first, when they do not fit: put before looking up anything a flush would invalidate. */
int  gather_put(SDL_GPUDevice *dev, int indices, const void *data, size_t size, uint32_t *offset);
/* Make room for both kinds, so that the two gather_put after it do not flush in between. */
int  gather_reserve(SDL_GPUDevice *dev, size_t vertex_bytes, size_t index_bytes);
/* For copies that must happen before every draw gathered so far and after the last flush. */
SDL_GPUCommandBuffer *gather_uploads(SDL_GPUDevice *dev);
void gather_draw(SDL_GPUDevice *dev, int list, const SDL_GPUColorTargetInfo *color,
                 const SDL_GPUDepthStencilTargetInfo *depth, const GatherDraw *draw);
/* Hand everything to the GPU. Needed before anything else uses a target, and before a texture
 * that a gathered draw samples is changed. 0: a submit failed. */
int  gather_flush(SDL_GPUDevice *dev);
/* Which gathering this is: it goes up with every flush. */
unsigned long gather_number(void);
int  gather_pending(void);
/* Release when the GPU has finished with what is gathered now. 0: nothing is gathered. */
int  gather_retire_texture(SDL_GPUTexture *t);
int  gather_retire_transfer_buffer(SDL_GPUTransferBuffer *t);
void gather_stats(void);

#endif
