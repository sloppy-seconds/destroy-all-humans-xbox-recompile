/* Shaders and pipelines made ahead of need: see dah_gpu_warm.h. */
#include "dah_gpu_warm.h"

#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WLOG(...) fprintf(stderr, "[WARM] " __VA_ARGS__)

#define MAGIC 0x314D524157484144ull         /* "DAHWARM1" */
#define MAX_SHADERS 2048
#define MAX_PIPELINES 4096
#define MAX_SOURCE (256u * 1024)
#define FIELDS 40

enum { WANTED, MAKING, MADE };              /* MADE with a NULL object: it failed */

typedef struct Shader {
    uint64_t hash;
    char *src;                              /* only for one read from the file, until made */
    uint8_t stage, samplers, uniform_buffers, state;
    SDL_GPUShader *object;
} Shader;

typedef struct Recipe {
    uint64_t vertex, fragment;              /* warm_shader's; vertex 0 is the fixed one */
    uint32_t f[FIELDS];
} Recipe;

typedef struct Pipeline {
    uint64_t hash;
    Recipe r;
    uint8_t state;
    SDL_GPUGraphicsPipeline *object;
} Pipeline;

/* In the file: this, then `size` bytes. */
typedef struct Record { uint32_t kind, size; uint64_t check; } Record;
typedef struct ShaderHead { uint32_t stage, samplers, uniform_buffers, unused; } ShaderHead;

static WarmSetup s_set;
static pthread_mutex_t s_mu = PTHREAD_MUTEX_INITIALIZER;    /* the tables and the file */
static pthread_cond_t s_made = PTHREAD_COND_INITIALIZER;
static Shader s_shader[MAX_SHADERS];
static Pipeline s_pipeline[MAX_PIPELINES];
static int s_shaders, s_pipelines;
static FILE *s_file;

uint64_t warm_hash(const void *data, size_t size, uint64_t h)
{
    const uint8_t *p = data;
    if (!h)
        h = 1469598103934665603ull;
    while (size--)
        h = (h ^ *p++) * 1099511628211ull;
    return h ? h : 1;
}

/* ---- the state of a pipeline as numbers, and back ---- */

static void fields(const SDL_GPUGraphicsPipelineCreateInfo *ci, int has_program, uint32_t f[FIELDS])
{
    const SDL_GPUColorTargetDescription *t = &ci->target_info.color_target_descriptions[0];
    const SDL_GPUColorTargetBlendState *b = &t->blend_state;
    const SDL_GPURasterizerState *r = &ci->rasterizer_state;
    const SDL_GPUDepthStencilState *d = &ci->depth_stencil_state;
    const uint32_t v[] = {
        (uint32_t)has_program, ci->primitive_type, ci->multisample_state.sample_count,
        ci->multisample_state.enable_alpha_to_coverage,
        t->format, b->enable_blend, b->src_color_blendfactor, b->dst_color_blendfactor, b->color_blend_op,
        b->src_alpha_blendfactor, b->dst_alpha_blendfactor, b->alpha_blend_op,
        b->enable_color_write_mask, b->color_write_mask,
        r->fill_mode, r->cull_mode, r->front_face, r->enable_depth_clip,
        d->enable_depth_test, d->enable_depth_write, d->compare_op, d->enable_stencil_test,
        d->front_stencil_state.fail_op, d->front_stencil_state.pass_op,
        d->front_stencil_state.depth_fail_op, d->front_stencil_state.compare_op,
        d->back_stencil_state.fail_op, d->back_stencil_state.pass_op,
        d->back_stencil_state.depth_fail_op, d->back_stencil_state.compare_op,
        d->compare_mask, d->write_mask,
        ci->target_info.has_depth_stencil_target, ci->target_info.depth_stencil_format,
    };
    _Static_assert(sizeof v <= FIELDS * sizeof *f, "FIELDS");
    memset(f, 0, FIELDS * sizeof *f);
    memcpy(f, v, sizeof v);
}

static void describe(const uint32_t f[FIELDS], SDL_GPUGraphicsPipelineCreateInfo *ci,
                     SDL_GPUColorTargetDescription *t)
{
    const uint32_t *v = f;
    SDL_GPUColorTargetBlendState *b = &t->blend_state;
    SDL_GPURasterizerState *r = &ci->rasterizer_state;
    SDL_GPUDepthStencilState *d = &ci->depth_stencil_state;

    memset(ci, 0, sizeof *ci);
    memset(t, 0, sizeof *t);
    ci->target_info.color_target_descriptions = t;
    ci->target_info.num_color_targets = 1;
    ci->vertex_input_state = s_set.layout[*v++ != 0];
    ci->primitive_type = *v++;
    ci->multisample_state.sample_count = *v++;
    ci->multisample_state.enable_alpha_to_coverage = *v++ != 0;
    t->format = *v++;
    b->enable_blend = *v++ != 0;
    b->src_color_blendfactor = *v++;
    b->dst_color_blendfactor = *v++;
    b->color_blend_op = *v++;
    b->src_alpha_blendfactor = *v++;
    b->dst_alpha_blendfactor = *v++;
    b->alpha_blend_op = *v++;
    b->enable_color_write_mask = *v++ != 0;
    b->color_write_mask = (Uint8)*v++;
    r->fill_mode = *v++;
    r->cull_mode = *v++;
    r->front_face = *v++;
    r->enable_depth_clip = *v++ != 0;
    d->enable_depth_test = *v++ != 0;
    d->enable_depth_write = *v++ != 0;
    d->compare_op = *v++;
    d->enable_stencil_test = *v++ != 0;
    for (int i = 0; i < 2; i++) {
        SDL_GPUStencilOpState *s = i ? &d->back_stencil_state : &d->front_stencil_state;
        s->fail_op = *v++;
        s->pass_op = *v++;
        s->depth_fail_op = *v++;
        s->compare_op = *v++;
    }
    d->compare_mask = (Uint8)*v++;
    d->write_mask = (Uint8)*v++;
    ci->target_info.has_depth_stencil_target = *v++ != 0;
    ci->target_info.depth_stencil_format = *v++;
}

/* ---- the file ---- */

/* With s_mu held. */
static void keep(uint32_t kind, const void *head, size_t head_size, const void *data, size_t size)
{
    Record r = { kind, (uint32_t)(head_size + size), warm_hash(data, size, warm_hash(head, head_size, 0)) };
    if (!s_file)
        return;
    if (fwrite(&r, sizeof r, 1, s_file) != 1 || fwrite(head, head_size, 1, s_file) != 1
        || (size && fwrite(data, size, 1, s_file) != 1) || fflush(s_file)) {
        WLOG("cannot write the file any more; nothing further is kept\n");
        fclose(s_file);                     /* a cut record at its end is dropped when it is read */
        s_file = NULL;
    }
}

/* Fill the tables from the file and leave it open for more, or start a new one. */
static void read_file(void)
{
    uint64_t head[2] = { 0 };
    FILE *f = fopen(s_set.path, "r+b");
    uint8_t *data = malloc(MAX_SOURCE + sizeof(ShaderHead) + 1);
    long good = sizeof head;
    Record r;

    if (f && data && fread(head, sizeof head, 1, f) == 1 && head[0] == MAGIC && head[1] == s_set.identity) {
        while (fread(&r, sizeof r, 1, f) == 1 && r.size && r.size <= MAX_SOURCE + sizeof(ShaderHead)
               && fread(data, r.size, 1, f) == 1 && warm_hash(data, r.size, 0) == r.check) {
            if (r.kind == 'S' && r.size > sizeof(ShaderHead) && s_shaders < MAX_SHADERS) {
                Shader *s = &s_shader[s_shaders];
                ShaderHead h;
                memcpy(&h, data, sizeof h);
                data[r.size] = 0;
                s->src = strdup((char *)data + sizeof h);
                s->stage = (uint8_t)h.stage;
                s->samplers = (uint8_t)h.samplers;
                s->uniform_buffers = (uint8_t)h.uniform_buffers;
                s->hash = warm_hash(s->src, s->src ? strlen(s->src) : 0, 0);
                s->state = WANTED;
                s_shaders += s->src != NULL;
            } else if (r.kind == 'P' && r.size == sizeof(Recipe) && s_pipelines < MAX_PIPELINES) {
                Pipeline *p = &s_pipeline[s_pipelines++];
                memcpy(&p->r, data, sizeof p->r);
                p->hash = r.check;
                p->state = WANTED;
            }
            good = ftell(f);
        }
        free(data);
        if (!fseek(f, good, SEEK_SET)) {    /* over a cut record, if there was one */
            s_file = f;
            return;
        }
        fclose(f);
        return;
    }
    free(data);
    if (f)
        fclose(f);
    if (!(s_file = fopen(s_set.path, "w+b"))) {
        WLOG("cannot write %s: shaders are not kept for the next start\n", s_set.path);
        return;
    }
    head[0] = MAGIC;
    head[1] = s_set.identity;
    if (fwrite(head, sizeof head, 1, s_file) != 1 || fflush(s_file)) {
        fclose(s_file);
        s_file = NULL;
    }
}

/* ---- making ---- */

/* With s_mu held; let go while compiling. */
static SDL_GPUShader *make_shader(Shader *s, const char *src)
{
    SDL_GPUShader *object = NULL;
    while (s->state == MAKING)
        pthread_cond_wait(&s_made, &s_mu);
    if (s->state == MADE)
        return s->object;
    s->state = MAKING;
    pthread_mutex_unlock(&s_mu);
    if (!s_set.compile(s->stage, src, s->samplers, s->uniform_buffers, &object))
        object = NULL;
    pthread_mutex_lock(&s_mu);
    s->object = object;
    s->state = MADE;
    free(s->src);
    s->src = NULL;
    pthread_cond_broadcast(&s_made);
    return object;
}

static SDL_GPUGraphicsPipeline *make_pipeline(Pipeline *p, const SDL_GPUGraphicsPipelineCreateInfo *ci)
{
    SDL_GPUGraphicsPipeline *object;
    while (p->state == MAKING)
        pthread_cond_wait(&s_made, &s_mu);
    if (p->state == MADE)
        return p->object;
    p->state = MAKING;
    pthread_mutex_unlock(&s_mu);
    object = SDL_CreateGPUGraphicsPipeline(s_set.device, ci);
    pthread_mutex_lock(&s_mu);
    p->object = object;
    p->state = MADE;
    pthread_cond_broadcast(&s_made);
    return object;
}

/* A shader the file names, with s_mu held. */
static SDL_GPUShader *shader_of(uint64_t hash)
{
    for (int i = 0; i < s_shaders; i++)
        if (s_shader[i].hash == hash)
            return make_shader(&s_shader[i], s_shader[i].src);
    return NULL;
}

static void *ahead(void *arg)
{
    const int n = s_pipelines, shaders = s_shaders;     /* as read: later ones are made by the draws */
    const Uint64 t0 = SDL_GetTicks();
    int made = 0;
    (void)arg;

    for (int i = 0; i < n; i++) {
        SDL_GPUGraphicsPipelineCreateInfo ci;
        SDL_GPUColorTargetDescription target;
        Pipeline *p = &s_pipeline[i];

        describe(p->r.f, &ci, &target);
        if (ci.multisample_state.sample_count != s_set.samples)
            continue;
        pthread_mutex_lock(&s_mu);
        ci.vertex_shader = p->r.vertex ? shader_of(p->r.vertex) : s_set.fixed_vertex_shader;
        ci.fragment_shader = shader_of(p->r.fragment);
        if (p->state == WANTED && ci.vertex_shader && ci.fragment_shader)
            made += make_pipeline(p, &ci) != NULL;
        pthread_mutex_unlock(&s_mu);
    }
    WLOG("%d of %d pipelines (%d shaders) made ahead in %.1f s\n", made, n, shaders,
         (double)(SDL_GetTicks() - t0) / 1000.0);
    return NULL;
}

void warm_start(const WarmSetup *setup)
{
    pthread_t t;
    s_set = *setup;
    if (!s_set.path)
        return;
    read_file();
    s_set.path = NULL;                      /* the caller's */
    if (s_pipelines && !pthread_create(&t, NULL, ahead, NULL))
        pthread_detach(t);
}

SDL_GPUShader *warm_shader(SDL_GPUShaderStage stage, const char *src, int samplers, int uniform_buffers)
{
    const size_t size = strlen(src);
    const uint64_t hash = warm_hash(src, size, 0);
    SDL_GPUShader *object = NULL;
    Shader *s;

    pthread_mutex_lock(&s_mu);
    for (int i = 0; i < s_shaders; i++)
        if (s_shader[i].hash == hash) {
            object = make_shader(&s_shader[i], src);
            pthread_mutex_unlock(&s_mu);
            return object;
        }
    if (s_shaders == MAX_SHADERS || size > MAX_SOURCE) {
        pthread_mutex_unlock(&s_mu);
        return s_set.compile(stage, src, samplers, uniform_buffers, &object) ? object : NULL;
    }
    s = &s_shader[s_shaders++];
    *s = (Shader){ .hash = hash, .stage = (uint8_t)stage, .samplers = (uint8_t)samplers,
                   .uniform_buffers = (uint8_t)uniform_buffers, .state = WANTED };
    if ((object = make_shader(s, src)) != NULL) {
        const ShaderHead h = { stage, (uint32_t)samplers, (uint32_t)uniform_buffers, 0 };
        keep('S', &h, sizeof h, src, size);
    }
    pthread_mutex_unlock(&s_mu);
    return object;
}

/* 0 for the fixed vertex shader; UINT64_MAX for one that is not ours. */
static uint64_t hash_of(const SDL_GPUShader *shader)
{
    if (shader == s_set.fixed_vertex_shader)
        return 0;
    for (int i = 0; i < s_shaders; i++)
        if (s_shader[i].object == shader)
            return s_shader[i].hash;
    return UINT64_MAX;
}

SDL_GPUGraphicsPipeline *warm_pipeline(const SDL_GPUGraphicsPipelineCreateInfo *ci, int has_program)
{
    SDL_GPUGraphicsPipeline *object;
    Recipe r;
    uint64_t hash;
    Pipeline *p;

    fields(ci, has_program, r.f);
    pthread_mutex_lock(&s_mu);
    r.vertex = hash_of(ci->vertex_shader);
    r.fragment = hash_of(ci->fragment_shader);
    hash = warm_hash(&r, sizeof r, 0);
    for (int i = 0; i < s_pipelines; i++)
        if (s_pipeline[i].hash == hash) {
            object = make_pipeline(&s_pipeline[i], ci);
            pthread_mutex_unlock(&s_mu);
            return object;
        }
    if (s_pipelines == MAX_PIPELINES || r.vertex == UINT64_MAX || r.fragment == UINT64_MAX || !r.fragment) {
        pthread_mutex_unlock(&s_mu);
        return SDL_CreateGPUGraphicsPipeline(s_set.device, ci);
    }
    p = &s_pipeline[s_pipelines++];
    *p = (Pipeline){ .hash = hash, .r = r, .state = WANTED };
    if ((object = make_pipeline(p, ci)) != NULL)
        keep('P', &r, sizeof r, NULL, 0);
    pthread_mutex_unlock(&s_mu);
    return object;
}
