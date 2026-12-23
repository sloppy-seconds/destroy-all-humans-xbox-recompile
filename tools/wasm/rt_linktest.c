/* tools/wasm_link_test.sh: the runtime surface the lifted game code needs, as the
 * smallest definitions that link. Registers and FPU/XMM/MMX state are real; the
 * kernel lookup, the readable-C overrides and the probes are stubs. A link test only. */
#define RECOMP_GENERATED_CODE
#include "recomp_funcs.h"
#include <stdio.h>
RECOMP_TLS uint32_t g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi, g_ebp, g_seh_ebp, g_fs_base, g_eflags, g_mxcsr;
RECOMP_TLS double g_fp_stack[8]; RECOMP_TLS int g_fp_top, g_df, g_fp_cmp;
RECOMP_TLS uint16_t g_fp_control_word, g_fp_cc;
RECOMP_TLS RecompXmm g_xmm0, g_xmm1, g_xmm2, g_xmm3, g_xmm4, g_xmm5, g_xmm6, g_xmm7;
RECOMP_TLS RecompMmx g_mm0, g_mm1, g_mm2, g_mm3, g_mm4, g_mm5, g_mm6, g_mm7;
ptrdiff_t g_xbox_mem_offset; uint32_t g_xbox_code_lo = 0x11000, g_xbox_code_hi = 0x29FC20;
volatile uint32_t g_icall_trace[ICALL_TRACE_SIZE]; volatile uint32_t g_icall_trace_idx; volatile uint64_t g_icall_count;
int recomp_manual_override_count; unsigned long recomp_manual_dispatch_calls;
void (*recomp_lookup_manual(uint32_t va))(void) { (void)va; return 0; }
recomp_func_t recomp_lookup_kernel(uint32_t va) { fprintf(stderr, "kernel 0x%08X\n", va); return 0; }
void recomp_debug_service(uint32_t s, uint32_t a) { (void)s; (void)a; }
static jmp_buf s_jb[64]; static uint32_t s_jbva[64]; static int s_njb;
jmp_buf *recomp_setjmp_slot(uint32_t va) { for (int i = 0; i < s_njb; i++) if (s_jbva[i] == va) return &s_jb[i]; s_jbva[s_njb] = va; return &s_jb[s_njb++]; }
int recomp_guest_longjmp(uint32_t va, uint32_t v) { longjmp(*recomp_setjmp_slot(va), (int)v); }
void xbox_Cpuid(uint32_t l, uint32_t s, uint32_t o[4]) { (void)l; (void)s; o[0] = o[1] = o[2] = o[3] = 0; }
void recomp_icall_fail_log(uint32_t va) { fprintf(stderr, "icall fail 0x%08X\n", va); }
void recomp_icall_not_code_log(uint32_t va) { fprintf(stderr, "icall not code 0x%08X\n", va); }
uint64_t xbox_ReadTimeStampCounter(void) { return 0; }
uint32_t xbox_PortIn(uint32_t p, int w) { (void)p; (void)w; return 0; }
void xbox_PortOut(uint32_t p, uint32_t v, int w) { (void)p; (void)v; (void)w; }
void recomp_unimpl(const char *t, uint32_t va) { fprintf(stderr, "unimpl %s 0x%08X\n", t, va); }
