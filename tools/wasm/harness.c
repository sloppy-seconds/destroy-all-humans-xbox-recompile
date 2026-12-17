/* Run one lifted guest routine on a captured state and write the state it leaves
 * (issue 047). Built twice from the same sources by tools/wasm_build.sh, native and
 * wasm, so the two outputs can be compared byte for byte, and both against the live
 * run's own state at the routine's return.
 *
 *   harness <va-hex> <in.ram> <in.regs> <out.ram> <out.regs>
 *
 * The .ram files are the guest's two 64 MB stores, RAM then the contiguous window
 * (tools/wasm/xbox_ptr_fold.h); the .regs files the register globals in
 * the order of REGS below, as the capture script (gdb, at the routine's entry and at
 * its return, other threads held) writes them. The routine runs exactly as lifted:
 * no readable-C overrides, the kernel not present (a kernel call prints and fails). */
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

static void io(const char *path, void *buf, size_t n, int wr)
{
    FILE *f = fopen(path, wr ? "wb" : "rb");
    if (!f || (wr ? fwrite(buf, 1, n, f) : fread(buf, 1, n, f)) != n) {
        fprintf(stderr, "harness: %s %s failed\n", wr ? "write" : "read", path);
        exit(2);
    }
    if (!wr && fgetc(f) != EOF) { fprintf(stderr, "harness: %s is longer than %zu\n", path, n); exit(2); }
    fclose(f);
}
static void regs_io(const char *path, int wr)
{
    REGS_TABLE;
    size_t total = 0;
    for (size_t i = 0; i < NREGS; i++) total += REGS[i].n;
    unsigned char *b = malloc(total), *q = b;
    if (!wr) io(path, b, total, 0);
    for (size_t i = 0; i < NREGS; q += REGS[i].n, i++)
        wr ? memcpy(q, REGS[i].p, REGS[i].n) : memcpy(REGS[i].p, q, REGS[i].n);
    if (wr) io(path, b, total, 1);
    free(b);
}

int main(int argc, char **argv)
{
    if (argc != 6) { fprintf(stderr, "usage: harness va in.ram in.regs out.ram out.regs\n"); return 2; }
    uint32_t va = (uint32_t)strtoul(argv[1], 0, 16);
    unsigned char *mem = calloc(1, XBOX_FOLD_SIZE);
    g_xbox_mem_offset = (ptrdiff_t)(uintptr_t)mem;
    io(argv[2], mem, 2 * XBOX_FOLD_RAM, 0);
    regs_io(argv[3], 0);
    recomp_func_t fn = recomp_lookup(va);
    if (!fn) { fprintf(stderr, "harness: 0x%08X not in the dispatch table\n", va); return 2; }
    fn();
    io(argv[4], mem, 2 * XBOX_FOLD_RAM, 1);
    regs_io(argv[5], 1);
    fprintf(stderr, "harness: 0x%08X returned, eax %08X esp %08X, %llu indirect calls\n",
            va, g_eax, g_esp, (unsigned long long)g_icall_count);
    return 0;
}

uint32_t xbox_fold_fault(uint32_t va)
{
    fprintf(stderr, "harness: guest access to unmapped 0x%08X (native would fault)\n", va);
    exit(3);
}
