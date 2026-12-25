/*
 * Shaders and pipelines made ahead of need.
 *
 * A new pipeline costs a headset about 45 ms, in the middle of the frame that first needs it,
 * and a new effect can need six at once. What a run makes is therefore kept in a file; the next
 * run makes all of it again on a thread of its own while the title and the loading screens are
 * up. A draw that comes before its pipeline's turn makes it itself, as without the file.
 *
 * Entries are known by their content (the shader's text, the pipeline's state), so nothing in the
 * file depends on the order things happened in. The file is written on the player's device from
 * their own copy of the game, and holds shaders translated from it: never ship one.
 */
#ifndef DAH_GPU_WARM_H
#define DAH_GPU_WARM_H

#include <SDL3/SDL_gpu.h>
#include <stdint.h>

typedef struct WarmSetup {
    SDL_GPUDevice *device;
    const char *path;                       /* NULL: keep nothing, make nothing ahead */
    uint64_t identity;                      /* another value in the file: it is started afresh */
    int (*compile)(SDL_GPUShaderStage stage, const char *src, int samplers, int uniform_buffers,
                   SDL_GPUShader **out);    /* any thread */
    SDL_GPUShader *fixed_vertex_shader;     /* for batches without a vertex program */
    SDL_GPUVertexInputState layout[2];      /* its vertices, and a program's; must stay valid */
    SDL_GPUSampleCount samples;             /* pipelines for another count are not made ahead */
} WarmSetup;

uint64_t warm_hash(const void *data, size_t size, uint64_t h);      /* h: 0, or to go on from */

void warm_start(const WarmSetup *setup);

/* The shader for this text, made now if it is new. NULL if it does not compile. */
SDL_GPUShader *warm_shader(SDL_GPUShaderStage stage, const char *src, int samplers, int uniform_buffers);

/* The pipeline for this description, whose shaders are the fixed one or came from warm_shader,
 * and whose vertex input is layout[has_program]. One colour target. */
SDL_GPUGraphicsPipeline *warm_pipeline(const SDL_GPUGraphicsPipelineCreateInfo *ci, int has_program);

#endif
