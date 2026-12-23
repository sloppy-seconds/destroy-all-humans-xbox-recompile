/* In-process capture of one guest routine's call, for tools/wasm/harness.c (issue 042).
 *
 *   DAH_CAPTURE=<va-hex>:<hit>:<outdir>
 *
 * At the <hit>-th call of <va> (counted over every thread), writes
 *   <outdir>/in.ram   guest RAM (64 MB from VA 0) then the contiguous window (64 MB
 *                     from 0x80000000): the harness's two stores
 *   <outdir>/in.regs  the register globals in the harness's REGS order
 * then runs the lifted routine itself and writes out.ram / out.regs at its return.
 *
 * The same file is built into the native game and the wasm module
 * (tools/wasm_boot_build.sh), so a state can be captured in either build's own world
 * without gdb. Unlike tools/wasm/capture.py the other threads are not held: a
 * snapshot is consistent for what this thread reads only if no other thread writes
 * it meanwhile, so the live out.* is checked against the harness, never assumed. */
#define RECOMP_GENERATED_CODE
#include "recomp_funcs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define R(x) { &x, sizeof x }
#define REGS_TABLE struct { void *p; size_t n; } REGS[] = { \
    R(g_eax), R(g_ecx), R(g_edx), R(g_esp), R(g_ebx), R(g_esi), R(g_edi), R(g_ebp), \
    R(g_seh_ebp), R(g_fs_base), R(g_eflags), R(g_mxcsr), \
    R(g_fp_stack), R(g_fp_top), R(g_df), R(g_fp_cmp), R(g_fp_control_word), R(g_fp_cc), \
    R(g_xmm0), R(g_xmm1), R(g_xmm2), R(g_xmm3), R(g_xmm4), R(g_xmm5), R(g_xmm6), R(g_xmm7), \
    R(g_mm0), R(g_mm1), R(g_mm2), R(g_mm3), R(g_mm4), R(g_mm5), R(g_mm6), R(g_mm7), }
#define NREGS (sizeof REGS / sizeof REGS[0])

static uint32_t s_va, s_hit;
static char s_dir[512];
static volatile int s_count;

static void write_stores(const char *name)
{
    char path[600];
    FILE *f;
    snprintf(path, sizeof path, "%s/%s", s_dir, name);
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "[CAPTURE] cannot write %s\n", path); return; }
    for (uint32_t base = 0; base < 2; base++)
        for (uint32_t off = 0; off < 0x04000000u; off += 0x10000u)
            fwrite((const void *)XBOX_PTR((base ? 0x80000000u : 0u) + off), 1, 0x10000u, f);
    fclose(f);
}

static void write_regs(const char *name)
{
    REGS_TABLE;
    char path[600];
    FILE *f;
    snprintf(path, sizeof path, "%s/%s", s_dir, name);
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "[CAPTURE] cannot write %s\n", path); return; }
    for (size_t i = 0; i < NREGS; i++)
        fwrite(REGS[i].p, 1, REGS[i].n, f);
    fclose(f);
}

static void capture_call(void)
{
    recomp_func_t fn = recomp_lookup(s_va);
    int n = __atomic_add_fetch(&s_count, 1, __ATOMIC_RELAXED);

    if (n != (int)s_hit) {
        fn();
        return;
    }
    write_stores("in.ram");
    write_regs("in.regs");
    fn();
    write_stores("out.ram");
    write_regs("out.regs");
    fprintf(stderr, "[CAPTURE] 0x%08X call %d -> %s (eax %08X esp %08X)\n",
            s_va, n, s_dir, g_eax, g_esp);
}

/* Called first by recomp_lookup_manual. */
recomp_func_t dah_capture_lookup(uint32_t va)
{
    static int init;
    if (!init) {
        const char *e = getenv("DAH_CAPTURE");
        unsigned va_, hit;
        init = 1;
        if (e && sscanf(e, "%x:%u:%511s", &va_, &hit, s_dir) == 3) {
            s_va = va_;
            s_hit = hit;
            fprintf(stderr, "[CAPTURE] armed: 0x%08X call %u -> %s\n", s_va, s_hit, s_dir);
        }
    }
    return s_va && va == s_va ? capture_call : NULL;
}
