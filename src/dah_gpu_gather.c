/* See dah_gpu_gather.h. */
#include "dah_gpu_gather.h"

#include <SDL3/SDL.h>
#include "dah_xr_gpu.h"        /* the queue lock: without it the submits here race the OpenXR calls */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SETS 3                              /* gatherings the GPU may be working on */
#define FIRST_SIZE (4u << 20)
#define ROOM_FOR_FRAME (32u << 20)         /* grown to at most, unless one batch needs more */

typedef struct Arena {
    SDL_GPUBuffer *buffer;
    SDL_GPUTransferBuffer *staging;
    uint8_t *mapped;
    uint32_t size, used;
} Arena;

typedef struct Set {
    Arena arena[2];                         /* vertices, indices */
    SDL_GPUFence *fence;
    SDL_GPUTexture **textures;              /* to release once the fence has signalled */
    SDL_GPUTransferBuffer **transfers;
    int texture_n, texture_max, transfer_n, transfer_max;
} Set;

typedef struct Item {
    GatherDraw draw;
    uint32_t vertex_uniform, fragment_uniform;      /* offsets in s_uniform */
} Item;

typedef struct Pass {
    SDL_GPUColorTargetInfo color;
    SDL_GPUDepthStencilTargetInfo depth;
    int has_depth;
    uint32_t first, count;
} Pass;

typedef struct List {
    Item *item;
    Pass *pass;
    uint32_t items, item_max, passes, pass_max;
} List;

static Set s_set[SETS];
static uint32_t s_size[2] = { FIRST_SIZE, FIRST_SIZE };     /* doubled when a frame did not fit */
static int s_at, s_open;
static SDL_GPUCommandBuffer *s_uploads;
static List s_list[2];
static uint8_t *s_uniform;
static size_t s_uniform_used, s_uniform_max;
static unsigned long s_number = 1, s_draws, s_passes, s_overflows;

static int grow(void **p, uint32_t have, uint32_t *max, size_t size)
{
    void *q;
    uint32_t n;
    if (have < *max)
        return 1;
    n = *max ? *max * 2 : 256;
    if (!(q = realloc(*p, n * size)))
        return 0;
    *p = q;
    *max = n;
    return 1;
}

static int arena_room(SDL_GPUDevice *dev, Arena *a, int indices, uint32_t size)
{
    if (a->size < size || a->size < s_size[indices]) {
        uint32_t n = s_size[indices];
        while (n < size)
            n *= 2;
        if (a->buffer)
            SDL_ReleaseGPUBuffer(dev, a->buffer);
        if (a->staging)
            SDL_ReleaseGPUTransferBuffer(dev, a->staging);
        a->buffer = SDL_CreateGPUBuffer(dev, &(SDL_GPUBufferCreateInfo){
            .usage = indices ? SDL_GPU_BUFFERUSAGE_INDEX : SDL_GPU_BUFFERUSAGE_VERTEX, .size = n });
        a->staging = SDL_CreateGPUTransferBuffer(dev, &(SDL_GPUTransferBufferCreateInfo){
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = n });
        a->size = a->buffer && a->staging ? n : 0;
    }
    return a->size >= size;
}

/* Start a gathering: wait until the GPU has finished with this set's last one. */
static int open_set(SDL_GPUDevice *dev)
{
    Set *s;
    if (s_open)
        return 1;
    s_at = (s_at + 1) % SETS;
    s = &s_set[s_at];
    if (s->fence) {
        if (!SDL_WaitForGPUFences(dev, true, &s->fence, 1))
            fprintf(stderr, "[GPU] gather: fence wait failed: %s\n", SDL_GetError());
        SDL_ReleaseGPUFence(dev, s->fence);
        s->fence = NULL;
    }
    while (s->texture_n)
        SDL_ReleaseGPUTexture(dev, s->textures[--s->texture_n]);
    while (s->transfer_n)
        SDL_ReleaseGPUTransferBuffer(dev, s->transfers[--s->transfer_n]);
    s->arena[0].used = s->arena[1].used = 0;
    if (!(s_uploads = SDL_AcquireGPUCommandBuffer(dev)))
        return 0;
    return s_open = 1;
}

unsigned long gather_number(void) { return s_number; }
int gather_pending(void) { return s_open; }

SDL_GPUCommandBuffer *gather_uploads(SDL_GPUDevice *dev)
{
    return open_set(dev) ? s_uploads : NULL;
}

int gather_reserve(SDL_GPUDevice *dev, size_t vertex_bytes, size_t index_bytes)
{
    const size_t want[2] = { vertex_bytes, index_bytes };
    if (!open_set(dev))
        return 0;
    for (int k = 0; k < 2; k++) {
        const Arena *a = &s_set[s_at].arena[k];
        if (a->used && ((a->used + 15u) & ~15u) + want[k] > a->size) {
            if (s_size[k] < ROOM_FOR_FRAME)
                s_size[k] *= 2;
            s_overflows++;
            gather_flush(dev);
            if (!open_set(dev))
                return 0;
            break;
        }
    }
    for (int k = 0; k < 2; k++) {
        Arena *a = &s_set[s_at].arena[k];
        if (want[k] && !a->used && !arena_room(dev, a, k, (uint32_t)want[k]))
            return 0;
    }
    return 1;
}

int gather_put(SDL_GPUDevice *dev, int indices, const void *data, size_t size, uint32_t *offset)
{
    Arena *a;
    uint32_t at;

    if (!gather_reserve(dev, indices ? 0 : size, indices ? size : 0))
        return 0;
    a = &s_set[s_at].arena[indices != 0];
    at = (a->used + 15u) & ~15u;
    if (!a->mapped && !(a->mapped = SDL_MapGPUTransferBuffer(dev, a->staging, false)))
        return 0;
    memcpy(a->mapped + at, data, size);
    a->used = at + (uint32_t)size;
    *offset = at;
    return 1;
}

static uint32_t keep_uniform(const void *data, uint32_t size)
{
    const uint32_t at = (uint32_t)s_uniform_used;
    if (!data)
        return 0;
    if (s_uniform_used + size > s_uniform_max) {
        const size_t n = (s_uniform_max ? s_uniform_max : 1u << 20) * 2 + size;
        uint8_t *q = realloc(s_uniform, n);
        if (!q)
            return UINT32_MAX;
        s_uniform = q;
        s_uniform_max = n;
    }
    memcpy(s_uniform + at, data, size);
    s_uniform_used += size;
    return at;
}

/* A pass that only goes on where the last one stopped. */
static int goes_on(const Pass *p, const SDL_GPUColorTargetInfo *color,
                   const SDL_GPUDepthStencilTargetInfo *depth)
{
    return p->color.texture == color->texture && p->color.resolve_texture == color->resolve_texture
        && color->load_op == SDL_GPU_LOADOP_LOAD && p->has_depth == (depth != NULL)
        && (!depth || (p->depth.texture == depth->texture && depth->load_op == SDL_GPU_LOADOP_LOAD
                       && depth->stencil_load_op == SDL_GPU_LOADOP_LOAD));
}

void gather_draw(SDL_GPUDevice *dev, int list, const SDL_GPUColorTargetInfo *color,
                 const SDL_GPUDepthStencilTargetInfo *depth, const GatherDraw *draw)
{
    List *l = &s_list[list & 1];
    Item *it;

    if (!open_set(dev))
        return;
    if (!l->passes || !goes_on(&l->pass[l->passes - 1], color, depth)) {
        Pass *p;
        if (!grow((void **)&l->pass, l->passes, &l->pass_max, sizeof *l->pass))
            return;
        p = &l->pass[l->passes++];
        memset(p, 0, sizeof *p);
        p->color = *color;
        p->has_depth = depth != NULL;
        if (depth)
            p->depth = *depth;
        p->first = l->items;
    }
    if (!draw || !draw->pipeline || !grow((void **)&l->item, l->items, &l->item_max, sizeof *l->item))
        return;
    it = &l->item[l->items];
    it->draw = *draw;
    it->vertex_uniform = keep_uniform(draw->vertex_uniform, draw->vertex_uniform_size);
    it->fragment_uniform = keep_uniform(draw->fragment_uniform, draw->fragment_uniform_size);
    if (it->vertex_uniform == UINT32_MAX || it->fragment_uniform == UINT32_MAX)
        return;
    l->items++;
    l->pass[l->passes - 1].count++;
    s_draws++;
}

static void play(SDL_GPUCommandBuffer *cmd, const List *l, const Set *s)
{
    for (uint32_t i = 0; i < l->passes; i++) {
        const Pass *p = &l->pass[i];
        SDL_GPUGraphicsPipeline *bound = NULL;
        SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cmd, &p->color, 1, p->has_depth ? &p->depth : NULL);
        s_passes++;
        if (!rp)
            continue;
        for (uint32_t k = p->first; k < p->first + p->count; k++) {
            const Item *it = &l->item[k];
            const GatherDraw *d = &it->draw;
            if (d->pipeline != bound)
                SDL_BindGPUGraphicsPipeline(rp, bound = d->pipeline);
            if (d->has_blend_constants)
                SDL_SetGPUBlendConstants(rp, d->blend_constants);
            if (d->has_stencil_ref)
                SDL_SetGPUStencilReference(rp, d->stencil_ref);
            SDL_SetGPUViewport(rp, &d->viewport);
            SDL_SetGPUScissor(rp, &d->scissor);
            if (d->has_vertices)
                SDL_BindGPUVertexBuffers(rp, 0, &(SDL_GPUBufferBinding){
                    .buffer = s->arena[0].buffer, .offset = d->vertices }, 1);
            if (d->indexed)
                SDL_BindGPUIndexBuffer(rp, &(SDL_GPUBufferBinding){
                    .buffer = s->arena[1].buffer, .offset = d->indices }, SDL_GPU_INDEXELEMENTSIZE_32BIT);
            if (d->textures)
                SDL_BindGPUFragmentSamplers(rp, 0, d->texture, (Uint32)d->textures);
            if (d->vertex_uniform)
                SDL_PushGPUVertexUniformData(cmd, 0, s_uniform + it->vertex_uniform, d->vertex_uniform_size);
            if (d->fragment_uniform)
                SDL_PushGPUFragmentUniformData(cmd, 0, s_uniform + it->fragment_uniform,
                                               d->fragment_uniform_size);
            if (d->indexed)
                SDL_DrawGPUIndexedPrimitives(rp, d->count, 1, 0, 0, 0);
            else
                SDL_DrawGPUPrimitives(rp, d->count, 1, 0, 0);
        }
        SDL_EndGPURenderPass(rp);
    }
}

int gather_flush(SDL_GPUDevice *dev)
{
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUCopyPass *cp = NULL;
    Set *s = &s_set[s_at];
    int ok = 1;

    if (!s_open)
        return 1;
    for (int k = 0; k < 2; k++) {
        Arena *a = &s->arena[k];
        if (!a->mapped)
            continue;
        SDL_UnmapGPUTransferBuffer(dev, a->staging);
        a->mapped = NULL;
        if (!cp)
            cp = SDL_BeginGPUCopyPass(s_uploads);
        SDL_UploadToGPUBuffer(cp, &(SDL_GPUTransferBufferLocation){ .transfer_buffer = a->staging },
                              &(SDL_GPUBufferRegion){ .buffer = a->buffer, .size = a->used }, false);
    }
    if (cp)
        SDL_EndGPUCopyPass(cp);
    ok = SDL_SubmitGPUCommandBuffer(s_uploads);
    s_uploads = NULL;
    if ((cmd = SDL_AcquireGPUCommandBuffer(dev)) != NULL) {
        for (int k = 0; k < 2; k++)
            play(cmd, &s_list[k], s);
        s->fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    }
    ok = ok && s->fence;
    for (int k = 0; k < 2; k++)
        s_list[k].items = s_list[k].passes = 0;
    s_uniform_used = 0;
    s_open = 0;
    s_number++;
    return ok;
}

int gather_retire_texture(SDL_GPUTexture *t)
{
    Set *s = &s_set[s_at];
    uint32_t max = (uint32_t)s->texture_max;
    if (!s_open || !grow((void **)&s->textures, (uint32_t)s->texture_n, &max, sizeof *s->textures))
        return 0;
    s->texture_max = (int)max;
    s->textures[s->texture_n++] = t;
    return 1;
}

int gather_retire_transfer_buffer(SDL_GPUTransferBuffer *t)
{
    Set *s = &s_set[s_at];
    uint32_t max = (uint32_t)s->transfer_max;
    if (!s_open || !grow((void **)&s->transfers, (uint32_t)s->transfer_n, &max, sizeof *s->transfers))
        return 0;
    s->transfer_max = (int)max;
    s->transfers[s->transfer_n++] = t;
    return 1;
}

void gather_stats(void)
{
    if (s_draws)
        fprintf(stderr, "[GPU] gather: %lu draws in %lu passes and %lu submits, %lu for lack of room (%u + %u MB)\n",
                s_draws, s_passes, s_number - 1, s_overflows, s_size[0] >> 20, s_size[1] >> 20);
}
