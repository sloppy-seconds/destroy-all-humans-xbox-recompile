/**
 * YOUR_GAME_NAME - Recompiled Game Entry Point
 *
 * This is the Windows executable that hosts the recompiled game code.
 * It performs the following initialization sequence:
 *
 * 1. Load the original XBE file from disk
 * 2. Initialize the Xbox memory layout (map data sections to original VAs)
 * 3. Initialize the Xbox kernel replacement layer
 * 4. Initialize the kernel bridge (thunk table in Xbox memory)
 * 5. Set up game file paths for I/O redirection
 * 6. Initialize the stack pointer
 * 7. Install VEH crash handler for diagnostics
 * 8. Call the game's original entry point (recompiled)
 *
 * Customize this file for your game:
 *   - Set YOUR_GAME_ENTRY_POINT to the XBE entry point address
 *   - Set YOUR_GAME_XBE_PATH to where the XBE file lives
 *   - Set YOUR_GAME_DIR to the game data directory
 *   - Add any CRT global pre-initialization your game needs
 *   - Customize the VEH handler for game-specific crash diagnosis
 *
 * XBE Details (fill in from xbe_parser output):
 *   Title:       YOUR_GAME_NAME
 *   Title ID:    0x00000000
 *   Base addr:   0x00010000
 *   Entry point: 0x00000000
 *   Code size:   ~??? KB (.text)
 *   Sections:    ?? (list them)
 *   Kernel imports: ??
 */

/* dladdr and the ucontext register macros (REG_RIP) are GNU extensions, and
 * CMAKE_C_STANDARD 11 gives -std=c11, which defines __STRICT_ANSI__ and hides
 * them. Must precede every include. */
#define _GNU_SOURCE 1

#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#else
/* POSIX host: the toolkit's portable Win32 vocabulary comes in through
 * <xbox/xboxrecomp.h> -> xbox_memory_layout.h -> platform/xbox_winnt.h, so
 * BOOL/LONG/HANDLE/WINAPI all exist without windows.h. */
#include <signal.h>
#if defined(__ANDROID__)
#include "dah_android.h"  /* a host stack walk (bionic's is API 33), the log */
#include <SDL3/SDL_main.h>  /* main becomes SDL_main, which SDL's activity calls */
#elif !defined(__EMSCRIPTEN__)   /* wasm (tools/wasm_boot_build.sh): no host stack walk */
#include <execinfo.h>   /* backtrace: the fatal fault path needs a host stack walk */
#endif

/* Optional hook from src/dah_gpu_draw.c. Weak so a build without the GPU draw
 * path still links; the address is NULL when it is absent. The declaration is
 * what makes the name visible -- #pragma weak on its own declares nothing. */
extern void dah_gpu_draw_describe(void);
#pragma weak dah_gpu_draw_describe
#if !defined(__APPLE__)
#include <ucontext.h>   /* macOS: ucontext_t comes from <signal.h>/<sys/ucontext.h>;
                         * its <ucontext.h> is the deprecated routines, #error
                         * without _XOPEN_SOURCE */
#endif
#include <dlfcn.h>
#include <sys/time.h>
#include <sys/ucontext.h>
#if defined(__linux__)
#include <elf.h>      /* self-profiler symbols, read from /proc/self/exe */
#endif
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <string.h>
#include "dah_intro.h"
#include "dah_compat.h"
#include <math.h>

/* xboxrecomp runtime headers */
#include <xbox/xboxrecomp.h>

/* Generated register model + dispatch API (recomp_dispatch_init lives here). */
#include "recomp_types.h"
/* recomp_types.h pulls in the feedback header (and its macros) only when
 * RECOMP_ICALL_FEEDBACK is defined; a Release build leaves it out. */
#ifndef RECOMP_ICALL_FEEDBACK_INIT
#define RECOMP_ICALL_FEEDBACK_INIT() ((void)0)
#define RECOMP_ICALL_FEEDBACK_DUMP() ((void)0)
#endif

/*
 * If xboxrecomp.h is not an umbrella header in your setup, include
 * the individual headers directly:
 *
 * #include "kernel.h"
 * #include "xbox_memory_layout.h"
 * #include "d3d8_xbox.h"
 * #include "dsound_xbox.h"
 * #include "xinput_xbox.h"
 */

/* ── Global register state (defined in xbox_memory_layout.c) ── */

/* RECOMP_TLS is not optional here. The runtime defines these thread-local, and
 * a plain `extern` referencing a __declspec(thread) variable does not resolve
 * to the calling thread's copy -- it resolves to the image's TLS template. The
 * host side then writes g_esp somewhere the generated code never reads, so the
 * guest starts with every register at zero and faults immediately, having
 * apparently ignored the setup that visibly ran. */
extern RECOMP_TLS uint32_t g_eax, g_ecx, g_edx, g_esp;
extern RECOMP_TLS uint32_t g_ebx, g_esi, g_edi;
extern RECOMP_TLS uint32_t g_seh_ebp;
/* x87 and SSE state. Global for the same reason the volatile GPRs are: one
 * guest routine can lift to several C functions, so a value written in one
 * body is read in the next. Defined in xbox_memory_layout.c like the rest of
 * the register file. */
extern RECOMP_TLS double g_fp_stack[8];
extern RECOMP_TLS int g_fp_top;
extern RECOMP_TLS uint16_t g_fp_control_word;
extern RECOMP_TLS uint32_t g_mxcsr;
extern RECOMP_TLS int g_fp_cmp;
extern RECOMP_TLS RecompXmm g_xmm0, g_xmm1, g_xmm2, g_xmm3;
extern RECOMP_TLS RecompXmm g_xmm4, g_xmm5, g_xmm6, g_xmm7;
extern ptrdiff_t g_xbox_mem_offset;

/* ── XBE Constants ─────────────────────────────────────────── */

/*
 * From tools.xbe_parser output (see DECOMP_LOG.md Step 2):
 *   entry_point 0x000B27BB, base 0x00010000, image_size 0x0028FEC0
 *   title "Destroy All Humans!", XDK 5849, internal codename "ufo"
 * Forward slashes on purpose: they work on both Windows and POSIX.
 * Game and save folders: src/dah_paths.c (--game-disc, --save-dir, search order).
 */
#define YOUR_GAME_ENTRY_POINT   0x000B27BB  /* XBE entry point VA */
/* The game and save folders are resolved at start-up from the command line,
 * settings and a search (src/dah_paths.c); game_files/ in the working
 * directory is the last place looked. */
#include "dah_paths.h"
#define YOUR_GAME_XBE_PATH      dah_paths_xbe()
#define YOUR_GAME_DIR           dah_paths_game_dir()

/* ── Forward declarations ──────────────────────────────────── */

static BOOL load_xbe(const char *path, void **out_data, size_t *out_size);

/* Recompiled entry point (generated by recomp pipeline).
 * tools.disasm names the XBE entry function `entry` (detection_method
 * "entry_point"), so alias it to the name the boot sequence below calls. */
extern void entry(void);

/* NV2A GPU model (xemu-derived) in the toolkit's src/nv2a. Its header is not on
 * the public include path, so declare it here rather than widen the toolkit's
 * public surface for one call. */
void nv2a_hook_init(ptrdiff_t xbox_mem_offset);
static void xbe_entry_point(void) { entry(); }

/* ── VEH crash handler ─────────────────────────────────────── */

/*
 * Vectored Exception Handler for crash diagnostics.
 *
 * When the recompiled game hits an access violation, this handler prints
 * the faulting address, all Xbox register values, and a native stack trace.
 * This is your primary debugging tool during bring-up.
 *
 * Customize this for your game:
 *   - Add game-specific address checks (GPU register probes, etc.)
 *   - Add dumps of game-specific globals (heap handles, state flags)
 *   - Add SEH simulation if your game uses __try/__except
 */
/* Name the guest function a fault happened in, and recover the call chain.
 *
 * Recompiled code faults as ordinary native code, so the exception record
 * carries a host RIP and nothing else -- there is no guest program counter to
 * report, and the host address changes every build. Two things recover the
 * guest view:
 *
 *   - every generated function is a real symbol in the image (sub_005A03C0
 *     and so on), so the linker's PDB already maps host address back to guest
 *     function. dbghelp turns an anonymous RIP into that name.
 *
 *   - every lifted call pushes its guest return address onto the guest stack
 *     before jumping, so the stack still holds the chain. Scanning up from esp
 *     for values inside the code sections recovers it.
 *
 * ponytail: the stack scan is a scan, not a frame walk -- these are FPO frames
 * with no reliable ebp chain, so there is nothing to walk. It over-reports,
 * since addresses from returned-from calls linger below esp, but naming the
 * guest function is the whole question at a fault.
 *
 * Requires linking dbghelp and keeping the .pdb beside the .exe.
 */
static void print_guest_context(void *rip)
{
    /* SYMBOL_INFO is variable-length: the name is written past the struct, so
     * it must be over-allocated with MaxNameLen set to the slack. */
#ifdef _WIN32
    char buf[sizeof(SYMBOL_INFO) + 256];
    SYMBOL_INFO *sym = (SYMBOL_INFO *)buf;
    DWORD64 disp = 0;

    memset(buf, 0, sizeof(buf));
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 255;
    if (SymFromAddr(GetCurrentProcess(), (DWORD64)(uintptr_t)rip, &disp, sym))
        fprintf(stderr, "  in %s+0x%llX\n",
                sym->Name, (unsigned long long)disp);
#else
    /* dladdr is the POSIX equivalent of SymFromAddr for statically linked
     * symbols: every generated function is a real symbol in the image. */
    Dl_info info;
    if (dladdr(rip, &info) && info.dli_sname)
        fprintf(stderr, "  in %s+0x%lX\n", info.dli_sname,
                (unsigned long)((char *)rip - (char *)info.dli_saddr));
#endif

    if (g_xbox_mem_offset && g_esp) {
        const uint32_t *sp =
            (const uint32_t *)((uintptr_t)g_xbox_mem_offset + g_esp);
        int shown = 0, i;
        fprintf(stderr, "  guest stack (return addresses, innermost first):\n");
        for (i = 0; i < 256 && shown < 24; i++) {
            uint32_t v = sp[i];
            if (v > g_xbox_code_lo && v < g_xbox_code_hi) {
                fprintf(stderr, "    [esp+%-4d] 0x%08X\n", i * 4, v);
                shown++;
            }
        }
        /* When the frame is gone, say so, and fall back on what is left.
         *
         * A fault inside a block copy leaves no return address in range: the
         * copy is a host memmove and its caller's frame is further up than
         * this reaches. Worse, a copy that ran past its buffer overwrites the
         * stack itself, so the list comes out empty exactly when it is most
         * needed -- and an empty list under a promising heading reads like
         * "nothing to see" rather than "the evidence is destroyed". */
        if (!shown)
            fprintf(stderr, "    (no return addresses in range)\n");

        /* Everything below only pays for itself when the scan came back
         * empty. A crash where the chain was recovered already says what
         * happened, and burying that under another twenty lines makes the
         * common report worse to read. */
        if (!shown) {
            uint32_t k;

            /* The indirect-call history, which the stack cannot overwrite.
             * recomp_manual.c prints this too, but only from
             * recomp_icall_fail_log -- a page fault inside a block copy
             * never reaches that path, and this is the same information by
             * the route the fault actually took.
             *
             * Declared here rather than included: main.c does not pull in
             * recomp_types.h, and recomp_manual.c spells it the same way. */
            extern volatile uint32_t g_icall_trace[16];
            extern volatile uint32_t g_icall_trace_idx;

            fprintf(stderr, "  recent ICALL targets:");
            for (k = 0; k < 16; k++)
                fprintf(stderr, " %08X",
                        g_icall_trace[(g_icall_trace_idx + k) & 15]);
            fprintf(stderr, "\n");

            /* The frame unfiltered. The pointers and lengths handed to
             * whatever faulted live here and look nothing like code, so the
             * filter above drops exactly what is wanted. On the crash this
             * was written for, one of these words was the end of the mapped
             * RAM mirror -- which is what identified the fault as a copy
             * running off its buffer rather than a stray pointer. */
            for (i = 0; i < 20; i++)
                fprintf(stderr, "    raw[esp+%-4d] 0x%08X\n", i * 4, sp[i]);
        }
    }
}

/* The emulated APU.
 *
 * Two entry points that had no callers anywhere in the tree. apu_mmio_hook.c
 * documents apu_hook_handle_mmio as "called from VEH in main.c" and no main.c
 * called it; apu_decode_and_handle's first line is `if (!g_apu_state) return
 * false` and nothing assigned g_apu_state. So with RECOMP_AC97_READY set the
 * APU's registers were unmapped to be trapped, and every trap was then
 * declined and surfaced as an access violation on the first register
 * DirectSound touched. The VEH below now reaches apu_hook_handle_mmio
 * through the toolkit's xbox_VehMmioFault.
 *
 * Declared rather than included so this does not depend on src/apu being on
 * the include path. */
typedef struct MCPXAPUState MCPXAPUState;
extern MCPXAPUState *mcpx_apu_init_standalone(uint8_t *ram_ptr);
extern MCPXAPUState *g_apu_state;

#ifdef _WIN32
static LONG CALLBACK veh_handler(PEXCEPTION_POINTERS ep)
{
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        uintptr_t fault_addr = ep->ExceptionRecord->ExceptionInformation[1];

        /* GPU register stores are the toolkit's own handler's
         * (nv2a_win_veh, registered after this one so it runs first); a fault
         * that reaches here unhandled is reported like any other. */

        /* Trapped hardware registers (APU, USB OHCI) -> their models.
         *
         * The other half of RECOMP_AC97_READY: reporting the codec ready is
         * what lets DirectSoundCreate past its first gate, and from there it
         * drives the APU directly, so the registers have to fault to be seen.
         * "Handled" means the access was decoded and the instruction stepped
         * over, so execution resumes instead of unwinding. */
        if (xbox_VehMmioFault(ep))
            return EXCEPTION_CONTINUE_EXECUTION;

        RECOMP_ICALL_FEEDBACK_DUMP();

        fprintf(stderr, "[CRASH] Access violation at RIP=0x%llX, fault addr=0x%llX (%s)\n",
            (unsigned long long)ep->ContextRecord->Rip,
            (unsigned long long)fault_addr,
            ep->ExceptionRecord->ExceptionInformation[0] ? "write" : "read");
        fprintf(stderr, "  Xbox regs: eax=0x%08X ecx=0x%08X edx=0x%08X esp=0x%08X\n",
            g_eax, g_ecx, g_edx, g_esp);
        fprintf(stderr, "  Xbox regs: ebx=0x%08X esi=0x%08X edi=0x%08X\n",
            g_ebx, g_esi, g_edi);
        fprintf(stderr, "  Xbox VA of fault: 0x%08X\n",
            (uint32_t)(fault_addr - (uintptr_t)g_xbox_mem_offset));
        print_guest_context((void *)ep->ContextRecord->Rip);

        /*
         * TODO: Add game-specific diagnostics here. Examples:
         *
         * Dump CRT heap handle:
         *   uint32_t heap = *(uint32_t *)((uint8_t *)g_xbox_mem_offset + HEAP_HANDLE_VA);
         *   fprintf(stderr, "  CRT heap handle: 0x%08X\n", heap);
         *
         * Dump game state:
         *   uint32_t state = *(uint32_t *)((uint8_t *)g_xbox_mem_offset + GAME_STATE_VA);
         *   fprintf(stderr, "  Game state: %u\n", state);
         */

        /* Print native stack return addresses for debugging */
        {
            uintptr_t *sp = (uintptr_t *)ep->ContextRecord->Rsp;
            fprintf(stderr, "  Native stack (first 8 return addrs):\n");
            for (int i = 0; i < 64 && sp[i]; i++) {
                if (sp[i] >= 0x140000000ULL && sp[i] < 0x150000000ULL) {
                    fprintf(stderr, "    [%d] 0x%llX\n", i, (unsigned long long)sp[i]);
                }
            }
        }
        fflush(stderr);
    }

    return EXCEPTION_CONTINUE_SEARCH;
}

#else /* POSIX host */

/* POSIX counterpart of veh_handler above.
 *
 * The toolkit exposes the same trapped-MMIO dispatch on both hosts
 * (xbox_memory_layout.h): xbox_VehMmioFault takes a PEXCEPTION_POINTERS, and
 * xbox_PosixMmioFault takes the ucontext_t * plus si_addr. Returning from a
 * sigaction handler resumes the faulting instruction, which is exactly the
 * CONTINUE_EXECUTION case, so a handled MMIO access just returns.
 *
 * Installed before xbox_WatchdogStart() so the toolkit's watchdog chains
 * through to us rather than the other way round. */
/* ---- coalesced reporting for trapped-MMIO faults --------------------
 *
 * A trapped register faults once per access, and titles poll them. A 50-second
 * run of Destroy All Humans takes 85,550 of these and each one is five lines,
 * which is 99% of the log and enough of it to reach gigabytes before a run
 * ends. The interesting lines do not survive that.
 *
 * A fault site is reported in full the first time it is seen, then counted, and
 * a one-line running total is emitted every N repeats. A site not seen before
 * still prints immediately and in full, so nothing is hidden -- only repeats
 * fold. RECOMP_MMIO_LOG=1 restores the per-fault report; RECOMP_MMIO_LOG_EVERY
 * sets N (default 1000).
 *
 * This runs inside a signal handler: no allocation, no locks, no clock. The
 * counters are relaxed atomics, so a concurrent burst can under-count by a hit
 * or two. That is a log, not a correctness property.
 */
#define MMIO_LOG_SLOTS 256

typedef struct {
    atomic_uint_least32_t va;
    atomic_uint_least64_t rip;
    atomic_uint_least64_t hits;
} MmioLogSite;

static MmioLogSite s_mmio_sites[MMIO_LOG_SLOTS];
static atomic_int s_mmio_used;
static atomic_ullong s_mmio_folded;
static atomic_ullong s_mmio_untracked;
static int s_mmio_verbose;
static unsigned long long s_mmio_every = 1000;
static int s_mmio_init;

/* 1 if this fault should be reported in full now, 0 if it is a repeat. */
static int mmio_site_gate(uint32_t va, uintptr_t rip)
{
    unsigned long long h;
    const char *e;
    int used;
    size_t i;

    if (!s_mmio_init) {
        s_mmio_init = 1;
        s_mmio_verbose = getenv("RECOMP_MMIO_LOG") ? 1 : 0;
        e = getenv("RECOMP_MMIO_LOG_EVERY");
        if (e && *e) {
            unsigned long long v = strtoull(e, NULL, 10);
            if (v)
                s_mmio_every = v;
        }
    }
    if (s_mmio_verbose)
        return 1;

    used = atomic_load_explicit(&s_mmio_used, memory_order_relaxed);
    for (i = 0; i < (size_t)used; i++) {
        if (atomic_load_explicit(&s_mmio_sites[i].va, memory_order_relaxed) != va
         || atomic_load_explicit(&s_mmio_sites[i].rip, memory_order_relaxed)
                != (uint64_t)rip)
            continue;
        h = atomic_fetch_add_explicit(&s_mmio_sites[i].hits, 1,
                                      memory_order_relaxed) + 1;
        if (h % s_mmio_every) {
            atomic_fetch_add_explicit(&s_mmio_folded, 1, memory_order_relaxed);
            return 0;
        }
        fprintf(stderr, "[MMIO] 0x%08X hit %llu times (site %zu, RIP=%p; "
                        "%llu repeats folded so far)\n",
                va, h, i, (void *)rip,
                atomic_load_explicit(&s_mmio_folded, memory_order_relaxed));
        return 0;
    }

    if (used >= MMIO_LOG_SLOTS) {
        /* Out of tracking slots. Still surfaced, just not per-site: a brand new
         * site here would otherwise be invisible, which is the failure mode
         * this whole gate is supposed to avoid. */
        unsigned long long u =
            atomic_fetch_add_explicit(&s_mmio_untracked, 1,
                                      memory_order_relaxed) + 1;
        atomic_fetch_add_explicit(&s_mmio_folded, 1, memory_order_relaxed);
        if (u % s_mmio_every == 1) {
            fprintf(stderr, "[MMIO] site table full (%d); untracked fault "
                            "0x%08X at RIP=%p (%llu untracked so far). "
                            "RECOMP_MMIO_LOG=1 for every fault.\n",
                    MMIO_LOG_SLOTS, va, (void *)rip, u);
            return 0;
        }
        return 0;
    }

    i = (size_t)atomic_fetch_add_explicit(&s_mmio_used, 1, memory_order_relaxed);
    if (i < MMIO_LOG_SLOTS) {
        atomic_store_explicit(&s_mmio_sites[i].va, va, memory_order_relaxed);
        atomic_store_explicit(&s_mmio_sites[i].rip, (uint64_t)rip,
                              memory_order_relaxed);
        atomic_store_explicit(&s_mmio_sites[i].hits, 1, memory_order_relaxed);
    }
    return 1;                       /* new site: report it in full */
}

/* Guest memory at a register that looks like a pointer.
 *
 * A fault at an address that is NOT valid guest RAM means a pointer was corrupted
 * upstream, and the value it was loaded from is the thing worth seeing. By the
 * time the handler runs the register that held it may be gone, so dump what the
 * object registers still point at instead: the first dword of a C++ object is
 * its vtable index or pointer, which is usually the whole answer.
 *
 * Range-checked on purpose. Reading outside the mapped windows would fault inside
 * the fault handler, and a second crash while reporting the first is not
 * debuggable -- so only addresses inside the two windows that are always mapped
 * are touched. Low RAM covers the guest stack (~0x00F7xxxx), so the bound has to
 * reach past 0x00400000 or the stack dumps silently never print.
 */
static void dump_guest_ptr(const char *name, uint32_t v)
{
    if (!xbox_MemoryLayoutReady())   /* not the offset: 0 in a wasm build */
        return;
    if (!((v >= 0x00010000u && v <= 0x03FEF000u) ||
          (v >= 0x80000000u && v <= 0x83FF0000u)))
        return;
    const uint32_t *p = (const uint32_t *)((const uint8_t *)g_xbox_mem_offset + v);
    fprintf(stderr, "  [mem %s @0x%08X] %08X %08X %08X %08X\n",
            name, v, p[0], p[1], p[2], p[3]);
}

/* The full per-fault report, factored out of posix_fault_handler so it can go
 * out either before the MMIO dispatch (first sight of a site) or after it (a
 * fault that turned out not to be MMIO, which is fatal either way). */
static void report_fault(int sig, void *rip, uintptr_t fault, siginfo_t *si,
                         uint32_t fva)
{
    fprintf(stderr, "[CRASH] signal %d at RIP=%p, fault addr=0x%lX (%s)\n",
            sig, rip, (unsigned long)fault,
            si->si_code == SEGV_ACCERR ? "access" :
            si->si_code == SEGV_MAPERR ? "unmapped" : "other");
    /* No guest EIP to print: the static recompiler keeps the guest PC implicit
     * in the host code position, so there is nothing to read here. Mapping a
     * fault back to a guest function is what RECOMP_SELF_PROFILE is for. */
    fprintf(stderr, "  Xbox regs: eax=0x%08X ecx=0x%08X edx=0x%08X esp=0x%08X\n",
            g_eax, g_ecx, g_edx, g_esp);
    fprintf(stderr, "  Xbox regs: ebx=0x%08X esi=0x%08X edi=0x%08X\n",
            g_ebx, g_esi, g_edi);
    fprintf(stderr, "  Xbox VA of fault: 0x%08X\n", fva);
    /* The registers that plausibly name an object, not the ones that name a
     * value: a corrupted index shows up as the first dword of whatever survived. */
    dump_guest_ptr("esi", g_esi);
    dump_guest_ptr("edi", g_edi);
    dump_guest_ptr("ecx", g_ecx);
    dump_guest_ptr("esp", g_esp);
    /* Host backtrace. The static recompiler has no guest EIP to print, so when
     * the fault is in host code -- a library, the GPU path, an allocator --
     * this is the only thing that says where we are. RIP alone is a bare address
     * with no frame, which is useless for a fault at a small offset from NULL.
     * This path is fatal either way, so the cost of unwinding is irrelevant. */
#if !defined(__EMSCRIPTEN__)
    {
        void *bt[64];
        int n = backtrace(bt, (int)(sizeof bt / sizeof *bt));
        if (n > 0) {
            fprintf(stderr, "  host backtrace (%d frames):\n", n);
            backtrace_symbols_fd(bt, n, 2);
        }
    }
#endif
    /* The backtrace says "inside the NVIDIA driver"; only the GPU path knows
     * which batch was in flight when it faulted. */
    if (dah_gpu_draw_describe)
        dah_gpu_draw_describe();
    fflush(stderr);
}

/* The interrupted instruction's address, from a signal's ucontext. */
static inline void *uc_pc(const ucontext_t *uc)
{
#if defined(__APPLE__) && defined(__aarch64__)
    return (void *)uc->uc_mcontext->__ss.__pc;
#elif defined(__APPLE__) && defined(__x86_64__)
    return (void *)uc->uc_mcontext->__ss.__rip;
#elif defined(__x86_64__)
    return (void *)uc->uc_mcontext.gregs[REG_RIP];
#elif defined(__aarch64__)
    return (void *)uc->uc_mcontext.pc;
#else
    (void)uc;
    return NULL;
#endif
}

#if defined(__ANDROID__)
static struct sigaction s_prev_fault[3];    /* SIGSEGV, SIGBUS, SIGILL */
#endif

static void posix_fault_handler(int sig, siginfo_t *si, void *ucv)
{
    ucontext_t *uc = (ucontext_t *)ucv;
    uintptr_t fault = (uintptr_t)si->si_addr;
    void *rip = uc_pc(uc);

    /* The report is the first thing, before anything that can block, fault or
     * decide the fault was not a crash at all. Three separate ways this used to
     * lose a real segfault:
     *
     *   - the indirect-branch dump takes locks, and print_guest_context walks
     *     guest memory; with SA_NODEFER either dying here kills the report.
     *   - the MMIO dispatcher attributes a fault by address, and a worker that
     *     overran its host stack faulted somewhere it accepted as an aperture.
     *     It reported "handled", the handler resumed, and the title died with
     *     no record of the fault that started it. A normal run takes no MMIO
     *     faults at all, so saying the report first costs nothing.
     *   - a worker overflowing its stack has no stack left to run a handler on;
     *     that is what the alternate stack in install_crash_handler and in the
     *     compat layer's thread trampoline is for. */
    /* Folded reporting: a site already reported prints only a running total.
     * A fault that is NOT MMIO is fatal, so it still gets the full report even
     * when its address has been seen a thousand times as noise -- which is why
     * the report moved inside the gate rather than being dropped outright. */
    {
        uint32_t fva = (uint32_t)(fault - (uintptr_t)g_xbox_mem_offset);
        int fresh = mmio_site_gate(fva, (uintptr_t)rip);

        if (fresh)
            report_fault(sig, rip, fault, si, fva);

        if (xbox_PosixMmioFault(ucv, fault)) {
            if (fresh)
                fprintf(stderr, "[CRASH] attributed to MMIO, resuming\n");
            fflush(stderr);
            return;     /* decoded and stepped over: resume */
        }

        if (!fresh)
            report_fault(sig, rip, fault, si, fva);
    }

    /* A title that dies mid-boot is exactly the one whose indirect-branch
     * targets you want, so the observations still go out. */
    RECOMP_ICALL_FEEDBACK_DUMP();
    print_guest_context(rip);
    fflush(stderr);

#if defined(__ANDROID__)
    /* The report is still in the pipe to logcat, and the system's own handler,
     * which was here first, writes the tombstone. Returning to the fault with
     * it back in place gives it the real registers. */
    dah_android_log_flush();
    if (s_prev_fault[sig == SIGSEGV ? 0 : sig == SIGBUS ? 1 : 2].sa_sigaction) {
        sigaction(sig, &s_prev_fault[sig == SIGSEGV ? 0 : sig == SIGBUS ? 1 : 2], NULL);
        return;
    }
#endif

    /* Restore the default action and re-raise, so a debugger or core dump
     * still sees the real fault site instead of this handler's frame. */
    signal(sig, SIG_DFL);
    raise(sig);
}

static void self_prof_report(void);
void dah_readable_terminate_summary(void);   /* src/readable/registry.c */

static void posix_terminate_handler(int sig)
{
    /* `timeout` sends SIGTERM, and the toolkit's watchdog leaves the process
     * running after it prints -- so without this the feedback dump never gets
     * written, because atexit does not run for a signal-killed process. A hang
     * is exactly the case where the recorded indirect-branch targets matter. */
    self_prof_report();
    RECOMP_ICALL_FEEDBACK_DUMP();
    dah_readable_terminate_summary();   /* DAH_READABLE shadow/on: final counts */
    signal(sig, SIG_DFL);
    raise(sig);
}

static void install_crash_handler(void)
{
    struct sigaction sa;
    /* A guest thread that overruns its own stack faults on the very stack the
     * handler would need to run on, and the report is lost with it. An
     * alternate stack is the only way to hear about that class of crash, and
     * guest threads run on stacks the title sized, not the host. */
    static char alt_stack[128 * 1024];
    stack_t ss;

    memset(&ss, 0, sizeof(ss));
    ss.ss_sp = alt_stack;
    ss.ss_size = sizeof(alt_stack);
    ss.ss_flags = 0;
    if (sigaltstack(&ss, NULL) != 0)
        fprintf(stderr, "[CRASH] sigaltstack failed: %s\n", strerror(errno));

    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = posix_fault_handler;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
#if defined(__ANDROID__)
    sigaction(SIGSEGV, &sa, &s_prev_fault[0]);
    sigaction(SIGBUS,  &sa, &s_prev_fault[1]);
    sigaction(SIGILL,  &sa, &s_prev_fault[2]);
#else
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS,  &sa, NULL);
    sigaction(SIGILL,  &sa, NULL);
#endif

    signal(SIGTERM, posix_terminate_handler);
    signal(SIGINT,  posix_terminate_handler);
}

#endif /* _WIN32 */

/* ── WinMain ───────────────────────────────────────────────── */

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow)
{
    void *xbe_data = NULL;
    size_t xbe_size = 0;

    (void)hInstance;
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    /* The pushbuffer executor is what makes the GPU side of this title work:
     * it is how the back-end write semaphore gets released and how methods
     * reach the model at all (see dah_nv2a_sem_start in recomp_manual.c). The
     * toolkit leaves it opt-in because executing a pushbuffer writes guest
     * memory; this project needs it, so default it on. RECOMP_PB_EXEC=0 turns
     * it back off -- the toolkit tests presence, not value, so "0" has to be
     * removed rather than set. Must happen before the NV2A ack thread first
     * polls, which is why it is here and not next to the call below. */
    {
        const char *pb = getenv("RECOMP_PB_EXEC");
        if (!pb) setenv("RECOMP_PB_EXEC", "1", 1);
        else if (!strcmp(pb, "0")) unsetenv("RECOMP_PB_EXEC");
    }

    /* Destroy All Humans sizes its memory pools by probing the contiguous
     * arena: it allocates 2, 4, 8 ... doubling, frees each probe, and halves on
     * the first refusal to find the largest block it can have. The toolkit
     * leaves real reclaim opt-in (RECOMP_HEAP_RECLAIM) because freeing for real
     * shifts every later allocation address in every title that frees, and a
     * kept-but-owned free is harmless for a title that never gives memory back.
     * Here it is not harmless: without real frees the probe hoards the arena it
     * is measuring, concludes 16 MB is the largest block, and every allocation
     * after it fails. The title then hands a null destination and a garbage
     * count to a rep movsd in DirectSound's DownloadEffectsImage and burns a
     * core for a minute on a 4-billion-dword copy. With reclaim the probe
     * settles on 49 MB, the pool lands, and the spin is gone.
     * RECOMP_HEAP_RECLAIM=0 turns it off to compare. */
    {
        const char *hr = getenv("RECOMP_HEAP_RECLAIM");
        if (!hr) setenv("RECOMP_HEAP_RECLAIM", "1", 1);
        else if (!strcmp(hr, "0")) unsetenv("RECOMP_HEAP_RECLAIM");
    }

    /* Report the AC'97 codec ready and trap the bus-master writes that follow.
     * Without it DirectSoundCreate returns DSERR_NODRIVER, the DirectSound
     * object comes back null, and the title spins in DownloadEffectsImage
     * waiting on a mailbox nothing will clear. With it the title proceeds to
     * reset its audio channels, and the game reaches rendering: 3980 draws and
     * 445 flips where the default path managed zero of each.
     *
     * The toolkit left this opt-in because the write trap was never armed on
     * x86-64 Linux -- a title that got as far as a channel reset crashed on it.
     * That is fixed upstream, so the reason for opting out is gone.
     * RECOMP_AC97_READY=0 turns it off to compare. */
    {
        const char *ac = getenv("RECOMP_AC97_READY");
        if (!ac) setenv("RECOMP_AC97_READY", "1", 1);
        else if (!strcmp(ac, "0")) unsetenv("RECOMP_AC97_READY");
    }

    /* Walk the pushbuffer the way the DMA engine does, so the kick marker the
     * title's D3D ends every submission with reaches PGRAPH 0x400B10. Without
     * it that latch never fires, and D3D's fence wait -- compare the latch's
     * fence bits against the submitted semaphore, spin until they agree -- only
     * ends when the semaphore happens to be a multiple of 32, which it is not.
     * The toolkit keeps this opt-in because the walk relies on the GPU's
     * software-method interrupt, and a runtime that never delivers it leaves the
     * title asleep. This one does reach it: the fence wait disappears from the
     * profile entirely and the game gets from a static legal screen to its
     * title screen. RECOMP_PB_WALK=segment falls back to the old behaviour. */
    {
        const char *w = getenv("RECOMP_PB_WALK");
        if (!w) setenv("RECOMP_PB_WALK", "dma", 1);
        else if (!strcmp(w, "segment")) unsetenv("RECOMP_PB_WALK");
    }

    /* Keyboard as controller port 0. The title's own XInput is replaced in
     * recomp_manual.c and reads this, so without it there is no way to get past
     * PRESS START. Enter is START, arrows are the d-pad, WASD the left stick,
     * Z/X/C/V are A/B/X/Y. RECOMP_KEYBOARD=0 turns it off. */
    {
        const char *kb = getenv("RECOMP_KEYBOARD");
        if (!kb) setenv("RECOMP_KEYBOARD", "1", 1);
        else if (!strcmp(kb, "0")) unsetenv("RECOMP_KEYBOARD");
    }

    /* Game speed. The title swaps with presentation interval 2 (every swap,
     * measured 12-05: the flip hold's iv2 count) and advances its simulation
     * a fixed step per frame, so it is a 30 fps game that runs fast when
     * flips are not held: at 50 flips/s, once vertex programs moved to the
     * GPU, the character ran visibly fast. RECOMP_FLIP_PACING holds each flip
     * to last + interval vblanks; it needs a running vblank clock, so
     * RECOMP_VBLANK defaults to the tick here too (unset means no vblanks).
     * Measured: 30.08 flips/s headless and windowed, no hold timeouts.
     * RECOMP_FLIP_PACING=0 for throughput measurements (tools/bench_farm.sh). */
    {
        const char *fp = getenv("RECOMP_FLIP_PACING");
        if (!fp) setenv("RECOMP_FLIP_PACING", "1", 1);
        if ((!fp || strcmp(fp, "0")) && !getenv("RECOMP_VBLANK"))
            setenv("RECOMP_VBLANK", "immediate", 1);
    }

    /* Audio queue: 8 x 512 samples (85 ms) rather than the toolkit's 4 (43 ms).
     * DirectSound stopped the APU sequencer for 5-20 ms every ~45 ms (an EP
     * reboot with a 10 ms stall, now stopped by the toolkit's EP boot marker,
     * apu_dsp.c); the APU frame thread waits for a restart (apu_core.c, seq
     * hold) instead of playing silence, and the queue has to cover the wait.
     * 150 s farm run, headless, before the EP fix: 502 host starves (6.9 s)
     * at 4 buffers, 5 (68 ms) at 8; with it, 0. RECOMP_AUDIO_BUF_COUNT
     * overrides. */
    setenv("RECOMP_AUDIO_BUF_COUNT", "8", 0);

    /* Unbuffered output for immediate visibility during debugging */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    printf("=== YOUR_GAME_NAME - Static Recompilation ===\n");
    printf("Loading XBE...\n");

#ifdef _WIN32
    /* Install VEH handler (first handler in chain) */
    /* Load symbols up front rather than from inside the handler: at fault
     * time the process is already in a bad way, and SymInitialize
     * allocates. Failure is not fatal -- the handler prints no name. */
    SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
    SymInitialize(GetCurrentProcess(), NULL, TRUE);
    AddVectoredExceptionHandler(1, veh_handler);
#else
    install_crash_handler();
#endif

    /* Step 1: Load XBE */
    /* The bytes dah_paths checked, from the folder or out of the disc image. */
    if (!dah_paths_take_xbe(&xbe_data, &xbe_size)
            && !load_xbe(YOUR_GAME_XBE_PATH, &xbe_data, &xbe_size)) {
        fprintf(stderr, "Failed to load %s\n", YOUR_GAME_XBE_PATH);
        return 1;
    }
    printf("XBE loaded: %zu bytes\n", xbe_size);

    /* Step 2: Initialize Xbox memory layout */
    printf("Initializing Xbox memory layout...\n");
    if (!xbox_MemoryLayoutInit(xbe_data, xbe_size)) {
        MessageBoxA(NULL, "Failed to initialize Xbox memory layout.\n"
                    "The required virtual address range may be unavailable.",
                    "Recomp", MB_ICONERROR);
        free(xbe_data);
        return 1;
    }

    g_xbox_mem_offset = xbox_GetMemoryOffset();
    printf("Xbox memory mapped. Offset: 0x%llX\n", (unsigned long long)g_xbox_mem_offset);
#ifndef _WIN32
    /* With the SDL3 window on the main thread, SDL's audio and gamepads are
     * started there now: after the layout, before anything here uses them. */
    {
        extern void dah_gpu_sdl3_after_layout(void);
        dah_gpu_sdl3_after_layout();
    }
#endif

    /* Bring up the emulated APU.
     *
     * Gated on the same variable that unmaps its registers, because the two
     * halves are useless apart: a trap with no model declines every access,
     * and a model nothing traps into never sees a register. The APU walks
     * Xbox physical RAM to find voice buffers, so it gets the guest RAM
     * base. */
    if (getenv("RECOMP_AC97_READY")) {
        g_apu_state = mcpx_apu_init_standalone((uint8_t *)xbox_GetMemoryBase());
        fprintf(stderr, "[BOOT] emulated APU %s\n",
                g_apu_state ? "up" : "FAILED to initialise");
    }

    /* Step 3: Initialize Xbox kernel */
    printf("Initializing Xbox kernel replacement...\n");
    xbox_kernel_init();

    /* Step 4: Set game directory for file I/O path translation */
    {
        extern void xbox_path_init(const char *game_dir, const char *save_dir);
        xbox_path_init(YOUR_GAME_DIR, dah_paths_save_dir());
    }

    /* Step 5: Initialize kernel bridge (thunk table in Xbox memory) */
    printf("Initializing kernel bridge...\n");
    xbox_kernel_bridge_init();

    /* Step 6: Initialize stack */
    g_esp = XBOX_STACK_TOP;

    /*
     * TODO: Pre-initialize CRT globals if needed.
     *
     * Many Xbox games use the MSVC CRT. The CRT's __heap_init sets up a
     * heap descriptor at a game-specific address. You may need to
     * pre-initialize __active_heap to avoid small-block heap issues:
     *
     *   uint32_t *active_heap = (uint32_t *)((uint8_t *)g_xbox_mem_offset + ACTIVE_HEAP_VA);
     *   *active_heap = 1;  // 1 = system heap (HeapAlloc), avoids SBH init
     *
     * Find ACTIVE_HEAP_VA by searching the disassembly for __heap_init
     * or by looking for the CRT's __active_heap global in the data section.
     */

    printf("\n=== Initialization complete ===\n");
    printf("Entry point: 0x%08X\n", YOUR_GAME_ENTRY_POINT);
    printf("ESP: 0x%08X\n", g_esp);

    /* Build the flat dispatch table before the guest runs.
     *
     * Without this recomp_lookup falls back to a binary search over the
     * whole function table -- roughly log2(n) branches on *every*
     * indirect call, which for a 45,000-function C++ title is about 16
     * every time the game goes through a vtable. Half-Life 2 spent most
     * of its static initialisation inside recomp_lookup for exactly this
     * reason, and it read as a hang.
     *
     * Optional by design: if the allocation fails the search still works,
     * so a failure is worth one line and not a fatal error. */
    if (!recomp_dispatch_init())
        fprintf(stderr, "[BOOT] flat dispatch unavailable; "
                        "indirect calls will use the binary search\n");
    {   /* DAH_READABLE=replay: verify readable routines on captured calls, no game
         * (src/readable/replay.c); exits with its verdict */
        extern int dah_readable_replay_if_asked(void);
        int rc = dah_readable_replay_if_asked();
        if (rc >= 0) { fflush(stdout); fflush(stderr); _exit(rc); }
    }

    /* GPU: route the title's NV2A register writes into the model.
     *
     * Without this the aperture is inert RAM: the title writes a doorbell bit,
     * polls for the GPU to clear it, and spins forever. Direct3D_CreateDevice
     * fails for exactly this reason and leaves D3D_g_pDevice NULL, which is
     * where every downstream symptom came from.
     *
     * Must run after xbox_MemoryLayoutInit (it protects mapped guest memory)
     * and before the entry point (the trap is registered once, here). */
    nv2a_hook_init(g_xbox_mem_offset);

    /* Arm the hang watchdog. Does nothing unless RECOMP_WATCHDOG_SECS is set,
     * and must be called from this thread -- the guest registers it samples are
     * thread-local, so it has to be handed the copies belonging to the thread
     * that runs guest code.
     *
     * Not optional boilerplate: without this call RECOMP_WATCHDOG_SECS is
     * silently inert, and the one diagnostic that tells a hang from slowness
     * does nothing while appearing to be set. */
    xbox_WatchdogStart();

    /* Step 7: Call the recompiled entry point */
    /* Registers the atexit() ICALL-feedback dump. Compiles away when
     * RECOMP_ICALL_FEEDBACK is not defined, so it is called unconditionally. */
    RECOMP_ICALL_FEEDBACK_INIT();

    /* Tell the pushbuffer executor where the title's GPU semaphore word is, so
     * its BACK_END_WRITE_SEMAPHORE_RELEASE lands where D3D_BlockOnTime is
     * looking. */
    extern void dah_nv2a_sem_start(void);
    dah_nv2a_sem_start();

    /* Optional SDL3 GPU back end for the pushbuffer executor (DAH_GPU_SDL3=1).
     * Milestone 0: colour clears run on the GPU, everything else still on the
     * CPU rasteriser. See src/dah_gpu_sdl3.c. */
    extern void dah_gpu_sdl3_start(void);
    dah_gpu_sdl3_start();

    printf("\nStarting game...\n");
    fflush(stdout);

    xbe_entry_point();

    printf("\nGame returned. Cleaning up...\n");

    /* Cleanup */
    xbox_kernel_shutdown();
    xbox_MemoryLayoutShutdown();
    free(xbe_data);

    return 0;
}

/* ── XBE Loading ───────────────────────────────────────────── */

static BOOL load_xbe(const char *path, void **out_data, size_t *out_size)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "Cannot open XBE: %s\n", path);
        return FALSE;
    }

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (size <= 0) {
        fclose(f);
        return FALSE;
    }

    void *data = malloc((size_t)size);
    if (!data) {
        fclose(f);
        return FALSE;
    }

    if (fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        fclose(f);
        return FALSE;
    }

    fclose(f);
    *out_data = data;
    *out_size = (size_t)size;
    return TRUE;
}

#ifndef _WIN32
/* ── RECOMP_SELF_PROFILE: name the guest function a spin loop is stuck in ──
 *
 * A guest thread burning a core tells you nothing on its own. The native
 * profile is a wall of translated blocks, and the guest has no program counter
 * to sample. The generated functions are named after the guest address they
 * were translated from (sub_001F05CF, Direct3D_CreateDevice), so sampling the
 * host PC and resolving it with dladdr names the guest function that owns the
 * time.
 *
 * This counts CPU time, not calls, which is the case RECOMP_TRACE_PROFILE
 * cannot see: it tallies entries, so a function entered once that then loops
 * for a minute never appears there. Here it appears at 100%.
 *
 * The handler only stores raw PCs. dladdr takes a loader lock and is not
 * async-signal-safe, so every resolution happens at report time. ITIMER_PROF
 * counts process CPU time and lands on whichever thread is burning it, so a
 * run with two spinning guest threads gets samples from both.
 *
 * RECOMP_SELF_PROFILE = milliseconds between samples (unset or 0 = off).
 * Reports on SIGTERM/SIGINT -- what a `timeout` run delivers -- and at exit.
 */
#define SELF_PROF_MAX 65536

static struct {
    const char *name;
    unsigned long long count;
} s_prof_top[2048];

static unsigned long long s_prof_pc[SELF_PROF_MAX];
static unsigned long long s_prof_n;
static int s_prof_reported;

/* Symbol table for turning a sampled host PC back into a guest function name.
 *
 * dladdr() is the obvious call and it is the wrong one: it takes the dynamic
 * loader's lock, and a sampling signal lands on a thread that may already be
 * inside the loader, so resolving from the handler -- or from a SIGTERM
 * handler, which is the same context -- deadlocks. Two threads reaching the
 * report at once deadlocked twice in testing.
 *
 * So the table is built once, at startup, by reading this executable's own
 * ELF symbol table: the generated functions are named after the guest address
 * they were translated from, which is exactly the name wanted, and a binary
 * search over a sorted array is async-signal-safe. */
struct self_prof_sym {
    unsigned long long addr, size;
    const char *name;
};
static struct self_prof_sym *s_syms;
static int s_nsyms;

static int self_prof_sym_cmp(const void *k, const void *e)
{
    unsigned long long pc = *(const unsigned long long *)k;
    const struct self_prof_sym *s = e;

    if (pc < s->addr)
        return -1;
    if (pc >= s->addr + (s->size ? s->size : 1))
        return 1;
    return 0;
}

static const char *self_prof_symname(unsigned long long pc)
{
    struct self_prof_sym *s;

    if (!s_syms)
        return "(no symbols)";
    s = bsearch(&pc, s_syms, (size_t)s_nsyms, sizeof s_syms[0],
                self_prof_sym_cmp);
    return s ? s->name : "(outside any function)";
}

static int self_prof_sym_sort(const void *a, const void *b)
{
    const struct self_prof_sym *x = a, *y = b;

    return (x->addr > y->addr) - (x->addr < y->addr);
}

static void self_prof_load_syms(void)
{
#if defined(__linux__)
    int fd = open("/proc/self/exe", O_RDONLY);
    struct stat st;
    void *m;
    Elf64_Ehdr *eh;
    Elf64_Shdr *sh;
    int i, n = 0;

    if (fd < 0 || fstat(fd, &st) != 0 || st.st_size < (off_t)sizeof *eh)
        return;
    m = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (m == MAP_FAILED)
        return;
    eh = (Elf64_Ehdr *)m;
    if (memcmp(eh->e_ident, ELFMAG, SELFMAG) != 0
            || eh->e_ident[EI_CLASS] != ELFCLASS64
            || eh->e_shoff == 0)
        return;

    /* Two passes: count, then fill. .symtab is stripped in some builds and
     * only .dynsym survives, so take whichever function symbols exist. */
    for (i = 0; i < eh->e_shnum; i++) {
        sh = (Elf64_Shdr *)((char *)m + eh->e_shoff + (size_t)i * eh->e_shentsize);
        if ((sh->sh_type == SHT_SYMTAB || sh->sh_type == SHT_DYNSYM)
                && sh->sh_link < eh->e_shnum)
            n += (int)(sh->sh_size / sh->sh_entsize);
    }
    if (n == 0)
        return;
    s_syms = calloc((size_t)n, sizeof s_syms[0]);
    if (!s_syms)
        return;
    for (i = 0; i < eh->e_shnum; i++) {
        Elf64_Shdr *st_sh;
        Elf64_Sym *sym;
        const char *str;
        unsigned j;

        sh = (Elf64_Shdr *)((char *)m + eh->e_shoff + (size_t)i * eh->e_shentsize);
        if (sh->sh_type != SHT_SYMTAB && sh->sh_type != SHT_DYNSYM)
            continue;
        if (sh->sh_link >= eh->e_shnum)
            continue;
        st_sh = (Elf64_Shdr *)((char *)m + eh->e_shoff
                               + (size_t)sh->sh_link * eh->e_shentsize);
        str = (const char *)m + st_sh->sh_offset;
        sym = (Elf64_Sym *)((char *)m + sh->sh_offset);
        for (j = 0; j < sh->sh_size / sh->sh_entsize; j++) {
            if (ELF64_ST_TYPE(sym[j].st_info) != STT_FUNC || !sym[j].st_value)
                continue;
            s_syms[s_nsyms].addr = sym[j].st_value;
            s_syms[s_nsyms].size = sym[j].st_size;
            s_syms[s_nsyms].name = str + sym[j].st_name;
            s_nsyms++;
        }
    }
    qsort(s_syms, (size_t)s_nsyms, sizeof s_syms[0], self_prof_sym_sort);
#endif  /* elsewhere: no symbols, the profile prints addresses */
}

static void self_prof_sample(int sig, siginfo_t *info, void *uc)
{
    unsigned long long i = s_prof_n;

    (void)sig;
    (void)info;
    if (i < SELF_PROF_MAX) {
        s_prof_pc[i] = (unsigned long long)(uintptr_t)uc_pc((ucontext_t *)uc);
        s_prof_n = i + 1;
    }
}

static int self_prof_cmp(const void *a, const void *b)
{
    const typeof(s_prof_top[0]) *x = a, *y = b;

    return (x->count < y->count) - (x->count > y->count);
}

static void self_prof_report(void)
{
    unsigned long long i, shown = 0;
    int used = 0, k;

    if (s_prof_n == 0) {
        fprintf(stderr, "[SELFPROF] no samples taken\n");
        fflush(stderr);
        return;
    }
    if (s_prof_reported)   /* the SIGTERM handler and atexit both reach this */
        return;
    s_prof_reported = 1;
    for (i = 0; i < s_prof_n; i++) {
        const char *nm = self_prof_symname(s_prof_pc[i]);
        int hit = -1;

        for (k = 0; k < used; k++)
            if (s_prof_top[k].name == nm) {
                hit = k;
                break;
            }
        if (hit < 0 && used < (int)(sizeof s_prof_top / sizeof s_prof_top[0])) {
            s_prof_top[used].name = nm;
            s_prof_top[used].count = 0;
            hit = used++;
        }
        if (hit >= 0)
            s_prof_top[hit].count++;
    }
    qsort(s_prof_top, (size_t)used, sizeof s_prof_top[0], self_prof_cmp);
    fprintf(stderr,
        "\n[SELFPROF] %llu samples, %d functions (guest names; +offset is the "
        "sampled block's host address, not a guest offset)\n",
        s_prof_n, used);
    for (k = 0; k < used && shown < 20; k++, shown++)
        fprintf(stderr, "  %6.2f%%  %s\n",
                100.0 * (double)s_prof_top[k].count / (double)s_prof_n,
                s_prof_top[k].name);
    fflush(stderr);
}

static void self_prof_signal(int sig)
{
    (void)sig;
    self_prof_report();
    _exit(0);
}

static void self_prof_init(void)
{
    const char *env = getenv("RECOMP_SELF_PROFILE");
    struct sigaction sa;
    struct itimerval it;
    long ms;

    if (!env || !*env)
        return;
    ms = strtol(env, NULL, 0);
    if (ms <= 0)
        ms = 10;
    self_prof_load_syms();

    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = self_prof_sample;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &sa, NULL);

    memset(&sa, 0, sizeof sa);
    sa.sa_handler = self_prof_signal;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    atexit(self_prof_report);
    it.it_interval.tv_sec = ms / 1000;
    it.it_interval.tv_usec = (ms % 1000) * 1000;
    it.it_value = it.it_interval;
    if (setitimer(ITIMER_PROF, &it, NULL) != 0) {
        perror("[SELFPROF] setitimer");
        return;
    }
    fprintf(stderr, "[SELFPROF] sampling every %ld ms\n", ms);
    fflush(stderr);
}
#endif /* !_WIN32 */

/* Console entry point (for debugging -- lets you see printf output) */
int xbox_HostWindowMain(int (*guest_main)(void));  /* src/video/fb_present_sdl.c */

/* The toolkit's SDL presenter owns the host window and runs the boot sequence
 * on a guest thread beside it. Hand it this wrapper rather than calling WinMain
 * directly when a window is wanted.
 */
static int dah_guest_main(void)
{
    return WinMain(NULL, NULL, NULL, 0);
}

int main(int argc, char **argv)
{
#if defined(__ANDROID__)
    dah_android_start();        /* the log: an app's stderr goes nowhere */
#endif
    /* First: where the game and the saves are. Nothing else can start
     * without them, and an error is best shown before the intro plays. */
    {
        int r = dah_paths_resolve(argc, argv);
        if (r != 0)
            return r == 2 ? 0 : r;      /* 2: --help */
    }
    /* A player's run -- double-clicked, no scripts, no variables -- gets the
     * game window and the GPU renderer, as tools/play.sh always set them.
     * Scripted and headless runs say so (RECOMP_HEADLESS, DAH_GPU_NOWIN) and
     * keep their own choice; DAH_GPU_SDL3=0 asks for the old CPU path. */
    if (!getenv("RECOMP_HEADLESS") && !getenv("DAH_GPU_NOWIN")) {
        setenv("DAH_GPU_SDL3", "1", 0);
        setenv("DAH_GPU_DRAW", "1", 0);
    }
    /* The graphics settings (settings.ini, the F1 menu), as environment
     * variables for everything that reads them: src/dah_settings.c. */
    {
        extern void dah_settings_startup(void);
        dah_settings_startup();
    }
#ifndef _WIN32
    /* Before anything else: the intro runs in a child, so the game process
     * has not touched the GPU driver yet (src/dah_intro.c). */
    if (dah_intro_run() == 2)
        return 0;                   /* window closed during the intro */
    self_prof_init();
#endif
#ifdef _WIN32
    return WinMain(GetModuleHandle(NULL), NULL, GetCommandLineA(), SW_SHOW);
#else
    /* Opt-in: a headless run -- dumps, profiling, CI -- wants no window and no
     * second thread, and the toolkit returns guest_main() directly when the
     * variable is unset anyway.
     */
    if (getenv("RECOMP_FB_WINDOW") && !getenv("RECOMP_HEADLESS")) {
        /* The presenter creates a GL context before the guest runs, and the
         * NVIDIA driver takes ground the fixed-address contiguous window needs:
         * layout init then reports "contiguous window at 0x80000000 failed
         * (error 8)" and the first touch of 0x8001003C kills the process.
         * RECOMP_EXT_VMA makes the span reservation claim the whole 4 GB guest
         * window first, so every view is carved out of ground already held and
         * there is nothing left to collide with. Scoped to the window path so
         * the headless configuration that everything else was measured on is
         * untouched.
         */
        if (!getenv("RECOMP_EXT_VMA")) setenv("RECOMP_EXT_VMA", "1", 1);
        return xbox_HostWindowMain(dah_guest_main);
    }
    /* With the SDL3 window, the main thread keeps the window and the guest
     * moves to a thread (src/dah_gpu_sdl3.c; required on macOS). Without one
     * this calls WinMain right here, as before. */
    {
        extern int dah_gpu_sdl3_run_main(int (*guest_main)(void));
        return dah_gpu_sdl3_run_main(dah_guest_main);
    }
#endif
}
