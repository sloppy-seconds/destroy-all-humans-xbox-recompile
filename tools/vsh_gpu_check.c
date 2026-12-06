/*
 * Differential test: NV2A vertex programs run by the CPU interpreter vs the
 * same programs translated to GLSL (nv2a_vsh_glsl.c) and run on the GPU.
 *
 * Input: the files RECOMP_VSH_CAPTURE=dir writes (see nv2a_vsh_interp.c):
 * each holds one program plus records of (inputs, all 192 constants, the
 * interpreter's output). Every record is re-run on the GPU in a compute shader
 * and the nine output vectors are compared bit for bit.
 *
 * Exact is the bar for programs whose ILU ops are only MOV (the arithmetic is
 * then plain IEEE add/multiply in the interpreter's order). Programs using
 * RCP/RCC/RSQ/EXP/LOG/LIT go through GPU division, sqrt, exp2, log2 and pow,
 * which Vulkan allows a few ULP of error; those report their worst distance.
 *
 * Build (from the project root):
 *   cc -O2 -std=c11 -o build/vsh_gpu_check tools/vsh_gpu_check.c \
 *      third_party/xboxrecomp/src/kernel/nv2a_vsh_glsl.c \
 *      -Ithird_party/xboxrecomp/src/kernel -I$(brew --prefix)/include \
 *      -L$(brew --prefix)/lib -Wl,-rpath,$(brew --prefix)/lib \
 *      -lSDL3 -lglslang -lglslang-default-resource-limits -lm
 * Run:  build/vsh_gpu_check <capture dir>/vsh_<hash>.bin ...   (-v: show mismatches)
 */
#include <SDL3/SDL.h>
#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nv2a_vsh_glsl.h"
#include "nv2a_vsh_interp.h"

#define NOUT 9                      /* pos d0 d1 fog t0 t1 t2 t3 ... as vec4 */
static const char *k_field[NOUT] = { "pos", "d0", "d1", "fog", "t0", "t1", "t2", "t3", "?" };

typedef struct {
    float in[NV2A_VSH_INPUTS][4];
    float c[NV2A_VSH_CONSTANTS][4];
    Nv2aVshOutput out;
} Record;

static SDL_GPUDevice *dev;

static uint32_t *compile_compute(const char *src, size_t *words)
{
    glslang_input_t in = {
        .language = GLSLANG_SOURCE_GLSL, .stage = GLSLANG_STAGE_COMPUTE,
        .client = GLSLANG_CLIENT_VULKAN, .client_version = GLSLANG_TARGET_VULKAN_1_0,
        .target_language = GLSLANG_TARGET_SPV,
        .target_language_version = GLSLANG_TARGET_SPV_1_0,
        .code = src, .default_version = 450, .default_profile = GLSLANG_NO_PROFILE,
        .messages = GLSLANG_MSG_DEFAULT_BIT, .resource = glslang_default_resource(),
    };
    glslang_shader_t *sh = glslang_shader_create(&in);
    glslang_program_t *pr;
    uint32_t *spv = NULL;

    if (!glslang_shader_preprocess(sh, &in) || !glslang_shader_parse(sh, &in)) {
        fprintf(stderr, "parse failed:\n%s\n", glslang_shader_get_info_log(sh));
        glslang_shader_delete(sh);
        return NULL;
    }
    pr = glslang_program_create();
    glslang_program_add_shader(pr, sh);
    if (glslang_program_link(pr, GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT)) {
        glslang_program_SPIRV_generate(pr, in.stage);
        *words = glslang_program_SPIRV_get_size(pr);
        spv = malloc(*words * 4);
        glslang_program_SPIRV_get(pr, spv);
    } else
        fprintf(stderr, "link failed:\n%s\n", glslang_program_get_info_log(pr));
    glslang_program_delete(pr);
    glslang_shader_delete(sh);
    return spv;
}

static int64_t ulp_dist(float a, float b)
{
    int32_t ia, ib;
    if (a == b || (a != a && b != b))
        return 0;
    if (a != a || b != b)
        return INT64_MAX;
    memcpy(&ia, &a, 4); memcpy(&ib, &b, 4);
    if (ia < 0) ia = (int32_t)0x80000000 - ia;
    if (ib < 0) ib = (int32_t)0x80000000 - ib;
    return llabs((int64_t)ia - (int64_t)ib);
}

/* Run n records of one program on the GPU; gpu_out receives n*NOUT vec4. */
static int run_gpu(const char *body, const Record *r, uint32_t n, float *gpu_out)
{
    static char src[1 << 20];
    size_t words = 0;
    uint32_t *spv, i;
    SDL_GPUComputePipeline *pipe;
    SDL_GPUBuffer *bin, *bc, *bout;
    SDL_GPUTransferBuffer *up, *down;
    uint32_t in_bytes = n * 16 * 16, c_bytes = n * 192 * 16, out_bytes = n * NOUT * 16;
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUFence *fence;
    int ok = 0;

    snprintf(src, sizeof src,
             "#version 450\n"
             "layout(local_size_x = 64) in;\n"
             "layout(std430, set = 0, binding = 0) readonly buffer In { vec4 vin[]; };\n"
             "layout(std430, set = 0, binding = 1) readonly buffer Cs { vec4 cst[]; };\n"
             "layout(std430, set = 1, binding = 0) buffer Out { vec4 vout[]; };\n"
             "layout(std140, set = 2, binding = 0) uniform P { uint n; };\n"
             "uint g_cbase;\n"
             "#define NV2A_C(i) cst[g_cbase + uint(i)]\n"
             "%s\n"
             "void main() {\n"
             "  uint id = gl_GlobalInvocationID.x;\n"
             "  if (id >= n) return;\n"
             "  g_cbase = id * 192u;\n"
             "  vec4 v[16];\n"
             "  for (int k = 0; k < 16; k++) v[k] = vin[id * 16u + uint(k)];\n"
             "  vec4 p, d0, d1, f, t0, t1, t2, t3;\n"
             "  nv2a_vsh(v, p, d0, d1, f, t0, t1, t2, t3);\n"
             "  uint o = id * %du;\n"
             "  vout[o] = p; vout[o+1u] = d0; vout[o+2u] = d1; vout[o+3u] = f;\n"
             "  vout[o+4u] = t0; vout[o+5u] = t1; vout[o+6u] = t2; vout[o+7u] = t3;\n"
             "  vout[o+8u] = vec4(0.0);\n"
             "}\n", body, NOUT);
    spv = compile_compute(src, &words);
    if (!spv)
        return 0;
    pipe = SDL_CreateGPUComputePipeline(dev, &(SDL_GPUComputePipelineCreateInfo){
        .code = (const Uint8 *)spv, .code_size = words * 4, .entrypoint = "main",
        .format = SDL_GPU_SHADERFORMAT_SPIRV, .num_readonly_storage_buffers = 2,
        .num_readwrite_storage_buffers = 1, .num_uniform_buffers = 1,
        .threadcount_x = 64, .threadcount_y = 1, .threadcount_z = 1 });
    free(spv);
    if (!pipe) {
        fprintf(stderr, "pipeline: %s\n", SDL_GetError());
        return 0;
    }
    bin = SDL_CreateGPUBuffer(dev, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ, .size = in_bytes });
    bc = SDL_CreateGPUBuffer(dev, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ, .size = c_bytes });
    bout = SDL_CreateGPUBuffer(dev, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE, .size = out_bytes });
    up = SDL_CreateGPUTransferBuffer(dev, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = in_bytes + c_bytes });
    down = SDL_CreateGPUTransferBuffer(dev, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = out_bytes });
    {
        uint8_t *m = SDL_MapGPUTransferBuffer(dev, up, false);
        for (i = 0; i < n; i++) {
            memcpy(m + i * 256, r[i].in, 256);
            memcpy(m + in_bytes + i * 3072, r[i].c, 3072);
        }
        SDL_UnmapGPUTransferBuffer(dev, up);
    }
    cmd = SDL_AcquireGPUCommandBuffer(dev);
    {
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_UploadToGPUBuffer(cp, &(SDL_GPUTransferBufferLocation){ up, 0 },
                              &(SDL_GPUBufferRegion){ bin, 0, in_bytes }, false);
        SDL_UploadToGPUBuffer(cp, &(SDL_GPUTransferBufferLocation){ up, in_bytes },
                              &(SDL_GPUBufferRegion){ bc, 0, c_bytes }, false);
        SDL_EndGPUCopyPass(cp);
    }
    {
        SDL_GPUStorageBufferReadWriteBinding wb = { .buffer = bout, .cycle = false };
        SDL_GPUComputePass *pass = SDL_BeginGPUComputePass(cmd, NULL, 0, &wb, 1);
        SDL_GPUBuffer *ro[2] = { bin, bc };
        SDL_BindGPUComputePipeline(pass, pipe);
        SDL_BindGPUComputeStorageBuffers(pass, 0, ro, 2);
        SDL_PushGPUComputeUniformData(cmd, 0, &n, 4);
        SDL_DispatchGPUCompute(pass, (n + 63) / 64, 1, 1);
        SDL_EndGPUComputePass(pass);
    }
    {
        SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cmd);
        SDL_DownloadFromGPUBuffer(cp, &(SDL_GPUBufferRegion){ bout, 0, out_bytes },
                                  &(SDL_GPUTransferBufferLocation){ down, 0 });
        SDL_EndGPUCopyPass(cp);
    }
    fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (fence && SDL_WaitForGPUFences(dev, true, &fence, 1)) {
        const void *m = SDL_MapGPUTransferBuffer(dev, down, false);
        memcpy(gpu_out, m, out_bytes);
        SDL_UnmapGPUTransferBuffer(dev, down);
        ok = 1;
    }
    if (fence)
        SDL_ReleaseGPUFence(dev, fence);
    SDL_ReleaseGPUTransferBuffer(dev, up);
    SDL_ReleaseGPUTransferBuffer(dev, down);
    SDL_ReleaseGPUBuffer(dev, bin);
    SDL_ReleaseGPUBuffer(dev, bc);
    SDL_ReleaseGPUBuffer(dev, bout);
    SDL_ReleaseGPUComputePipeline(dev, pipe);
    return ok;
}

int main(int argc, char **argv)
{
    static uint32_t prog[NV2A_VSH_SLOTS][4];
    static char body[1 << 19];
    int verbose = 0, a, files = 0, exact_progs = 0, fail_progs = 0;
    int64_t worst_all = 0;

    if (!SDL_Init(SDL_INIT_VIDEO) || !(dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, NULL))) {
        fprintf(stderr, "no GPU device: %s\n", SDL_GetError());
        return 2;
    }
    glslang_initialize_process();
    printf("device driver: %s\n", SDL_GetGPUDeviceDriver(dev));
    for (a = 1; a < argc; a++) {
        FILE *f;
        uint32_t hdr[3], n, nrec = 0, i, k, j;
        Record *r = NULL;
        float *g;
        int inexact = 0;
        uint64_t exact = 0, total = 0;
        int64_t worst = 0;
        int worst_field = -1;

        if (!strcmp(argv[a], "-v")) { verbose = 1; continue; }
        if (!(f = fopen(argv[a], "rb")) || fread(hdr, 4, 3, f) != 3 ||
            hdr[0] != 0x43485356u || hdr[2] > NV2A_VSH_SLOTS) {
            fprintf(stderr, "%s: not a capture\n", argv[a]);
            if (f) fclose(f);
            continue;
        }
        n = hdr[2];
        memset(prog, 0, sizeof prog);
        if (fread(prog, 16, n, f) != n) { fclose(f); continue; }
        for (;;) {
            Record t;
            if (fread(&t, sizeof t, 1, f) != 1) break;
            r = realloc(r, (nrec + 1) * sizeof *r);
            r[nrec++] = t;
        }
        fclose(f);
        files++;
        nv2a_vsh_program_hash((const uint32_t (*)[4])prog, 0, NULL, &inexact);
        if (nv2a_vsh_glsl((const uint32_t (*)[4])prog, 0, body, sizeof body) <= 0) {
            printf("%-40s  GENERATOR FAILED\n", strrchr(argv[a], '/') ? strrchr(argv[a], '/') + 1 : argv[a]);
            fail_progs++; free(r); continue;
        }
        if (!nrec) { free(r); continue; }
        g = malloc((size_t)nrec * NOUT * 16);
        if (!run_gpu(body, r, nrec, g)) {
            printf("%s  GPU RUN FAILED\n", argv[a]);
            fail_progs++; free(r); free(g); continue;
        }
        for (i = 0; i < nrec; i++) {
            const float *cpu = (const float *)&r[i].out;
            int rec_exact = 1;
            for (k = 0; k < 8; k++)
                for (j = 0; j < 4; j++) {
                    int64_t d = ulp_dist(cpu[k * 4 + j], g[(i * NOUT + k) * 4 + j]);
                    if (d) {
                        rec_exact = 0;
                        if (d > worst) { worst = d; worst_field = (int)k; }
                        if (verbose && d > 2)
                            printf("   rec %u %s.%c cpu %.9g gpu %.9g (%lld ulp)\n", i,
                                   k_field[k], "xyzw"[j], cpu[k * 4 + j],
                                   g[(i * NOUT + k) * 4 + j], (long long)d);
                    }
                }
            exact += rec_exact;
            total++;
        }
        printf("%-34s %3u insn %-8s %4llu/%-4llu exact  worst %lld ulp%s%s\n",
               strrchr(argv[a], '/') ? strrchr(argv[a], '/') + 1 : argv[a], n,
               inexact ? "ILU" : "plain", (unsigned long long)exact,
               (unsigned long long)total, (long long)worst,
               worst_field >= 0 ? " in " : "", worst_field >= 0 ? k_field[worst_field] : "");
        if (exact == total) exact_progs++;
        else if (!inexact) fail_progs++;      /* plain programs must be exact */
        if (worst > worst_all) worst_all = worst;
        free(r); free(g);
    }
    printf("\n%d programs: %d all-exact, %d failing the bar, worst %lld ulp overall\n",
           files, exact_progs, fail_progs, (long long)worst_all);
    glslang_finalize_process();
    SDL_DestroyGPUDevice(dev);
    SDL_Quit();
    return fail_progs ? 1 : 0;
}
