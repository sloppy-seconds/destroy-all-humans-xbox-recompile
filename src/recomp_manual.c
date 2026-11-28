/**
 * Manual function overrides and ICALL diagnostics
 *
 * This file provides:
 *   - recomp_lookup_manual()  : intercept specific Xbox VAs with hand-written code
 *   - recomp_icall_fail_log() : log when an indirect call target can't be resolved
 *   - ICALL trace ring buffer  : globals used by the RECOMP_ICALL macro
 *
 * The recomp pipeline generates an auto-dispatch table (recomp_lookup) that
 * resolves most function addresses. recomp_lookup_manual() is called FIRST,
 * giving you a chance to override any function with a custom implementation.
 *
 * Common reasons to add manual overrides:
 *   - Trace a function to understand call flow (wrap the generated version)
 *   - Fix a function the lifter translated incorrectly
 *   - Stub out a function that crashes (return early, set eax to a safe value)
 *   - Redirect a function to a native implementation (e.g., skip CRT init)
 *   - Intercept D3D/audio calls for custom rendering or sound
 */

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>   /* ptrdiff_t */

/* ── ICALL trace ring buffer ───────────────────────────────── */

/*
 * These globals are written by the RECOMP_ICALL macro (defined in
 * recomp_types.h) every time an indirect call is dispatched. When a
 * crash occurs, the VEH handler or recomp_icall_fail_log() can dump
 * the last 16 call targets to help you trace what happened.
 *
 * The runtime owns them: xbox_kernel defines all three in
 * src/kernel/xbox_memory_layout.c, and recomp_types.h declares them extern.
 * Declare, do not define -- a definition here as well is a duplicate symbol,
 * and a project copied from this template failed to link on all three:
 *
 *   xbox_memory_layout.obj : error LNK2005: g_icall_count already defined
 *                            in recomp_manual.obj
 */
extern volatile uint32_t g_icall_trace[16];
extern volatile uint32_t g_icall_trace_idx;
extern volatile uint64_t g_icall_count;

typedef void (*recomp_func_t)(void);

/* ── Register state (defined in xbox_memory_layout.c) ──────── */

extern uint32_t g_eax;
extern ptrdiff_t g_xbox_mem_offset;

/* ── Manual function overrides ─────────────────────────────── */

/*
 * Return a function pointer to override the given Xbox VA, or NULL
 * to fall through to the auto-generated dispatch table.
 *
 * This is called on every indirect call (RECOMP_ICALL) and every
 * direct call through the dispatch table, so keep it fast. A chain
 * of if-statements on uint32_t compiles to a simple comparison
 * sequence; for large override tables, consider a sorted array
 * with binary search.
 *
 * Examples of common override patterns:
 *
 *   // Trace wrapper: log entry/exit around the generated function
 *   extern void sub_00012345(void);
 *   static void traced_sub_00012345(void) {
 *       fprintf(stderr, "[TRACE] sub_00012345 entered, eax=0x%08X\n", g_eax);
 *       sub_00012345();
 *       fprintf(stderr, "[TRACE] sub_00012345 returned, eax=0x%08X\n", g_eax);
 *   }
 *
 *   // Stub: skip a function entirely (return 0 in eax)
 *   static void stub_00067890(void) {
 *       g_eax = 0;
 *   }
 *
 *   // Fix: replace a broken lifted function with correct C
 *   static void fixed_sub_000ABCDE(void) {
 *       // Read arguments from stack/registers per calling convention
 *       uint32_t arg1 = g_ecx;
 *       uint32_t arg2 = MEM32(g_esp + 4);
 *       // ... correct implementation ...
 *       g_eax = result;
 *   }
 */
recomp_func_t recomp_lookup_manual(uint32_t xbox_va)
{
    /*
     * TODO: Add your overrides here. Examples:
     *
     * if (xbox_va == 0x00012345) return traced_sub_00012345;
     * if (xbox_va == 0x00067890) return stub_00067890;
     * if (xbox_va == 0x000ABCDE) return fixed_sub_000ABCDE;
     */

    (void)xbox_va;
    return (recomp_func_t)0;
}

/* ── ICALL failure logging ─────────────────────────────────── */

/*
 * Called when RECOMP_ICALL cannot resolve a target address.
 * This usually means one of:
 *   - A vtable dispatch to an address not in the dispatch table
 *   - A function pointer loaded from uninitialized or corrupt memory
 *   - A kernel thunk address that the bridge doesn't handle
 *
 * During early bring-up you will see many of these. Most are harmless
 * (the ICALL macro pops the dummy return address and continues).
 * Focus on the ones that cause crashes or incorrect behavior.
 */
void recomp_icall_fail_log(uint32_t va)
{
    fprintf(stderr, "[ICALL] Failed to resolve VA 0x%08X (total calls: %llu)\n",
            va, (unsigned long long)g_icall_count);

    /* Dump last 16 call targets from the ring buffer */
    fprintf(stderr, "  Recent ICALL targets:\n");
    for (int i = 0; i < 16; i++) {
        int idx = (g_icall_trace_idx - 16 + i) & 15;
        if (g_icall_trace[idx])
            fprintf(stderr, "    [%2d] 0x%08X\n", i, g_icall_trace[idx]);
    }
    fflush(stderr);
}

/* An indirect call whose target is not code: a null or wild function pointer.
 *
 * Skipping these is right -- calling a data address is worse -- but skipping
 * them *silently* is not. They almost always arrive inside a loop, so the
 * symptom is a hang with no output rather than a diagnosable null vtable call.
 *
 * Rate-limited per address: a spin can produce millions of these, and the
 * useful information is which addresses occur, not how often.
 */
void recomp_icall_not_code_log(uint32_t va)
{
    enum { SLOTS = 16 };
    static uint32_t seen[SLOTS];
    static uint64_t hits[SLOTS];
    static int count;
    int i;

    for (i = 0; i < count; i++)
        if (seen[i] == va)
            break;
    if (i == count) {
        if (count == SLOTS)
            return;
        seen[count] = va;
        hits[count] = 0;
        count++;
    }
    hits[i]++;
    /* Report at 1, 10, 100, 1000 ... rather than once. A single line says a
     * wild pointer was skipped; the progression says it is being skipped in a
     * loop, which is the difference between a curiosity and the reason the
     * title is hung. */
    {
        uint64_t n = hits[i];
        while (n >= 10 && n % 10 == 0)
            n /= 10;
        if (n != 1)
            return;
    }
    fprintf(stderr, "[ICALL] target 0x%08X is not code -- skipped %llu time(s) "
                    "(null or wild function pointer, at call #%llu)\n",
            va, (unsigned long long)hits[i],
            (unsigned long long)g_icall_count);
    fflush(stderr);
}

/* ── Untranslated instructions ───────────────────────────────────────────
 *
 * The lifter emits RECOMP_UNIMPL(text, va) at every instruction it has no
 * translation for, in place of the bare comment it used to leave. The
 * instruction is still a no-op; this only stops the omission being silent.
 * RECOMP_UNIMPL_TRAP=1 aborts at the first hit, at the guest address of the
 * cause rather than wherever the damage surfaces. */
#include <stdlib.h>

void recomp_unimpl(const char *text, uint32_t va)
{
    static int printed;
    const char *trap = getenv("RECOMP_UNIMPL_TRAP");
    int stop = trap && *trap && *trap != '0';

    if (printed < 50 || stop) {
        printed++;
        fprintf(stderr,
                "[UNIMPL] untranslated instruction REACHED: `%s` at 0x%08X"
                " (a no-op; set RECOMP_UNIMPL_TRAP=1 to stop here)\n",
                text, va);
        fflush(stderr);
    }
    if (stop) abort();
}

/* ── NV2A fence write-back mirroring (superseded, opt-in) ─────────────
 *
 * Crude predecessor of the back-end write semaphore below: it copies the
 * device's submitted-work counter into the word D3D_BlockOnTime polls, with no
 * reference to what the pushbuffer actually asked for. Kept only as a fallback
 * and for comparison runs; RECOMP_FENCE_EMU=1 turns it on.
 *
 * Title-specific: D3D_g_pDevice is at 0x1E8968 in this XBE, named by
 * XbSymbolDatabase. That is why this lives in the project and not the toolkit.
 */

#include <pthread.h>
#include <unistd.h>

/* Declared by the runtime; recomp_types.h cannot be included here because it
 * re-declares the register globals this file already provides. */
extern ptrdiff_t g_xbox_mem_offset;
#define FENCE_MEM32(addr) (*(volatile uint32_t *)((uintptr_t)(uint32_t)(addr) + g_xbox_mem_offset))

#define DAH_D3D_G_PDEVICE  0x1E8968u   /* D3D_g_pDevice: pointer to device obj */
#define DAH_DEV_PROGRESS   0x2Cu       /* submitted-work counter               */
#define DAH_DEV_WBPTR      0x30u       /* pointer to the write-back slot       */

static volatile int g_fence_run;

/* MEM32 adds g_xbox_mem_offset to whatever it is handed, so an unmapped
 * address segfaults instead of failing politely. The write-back slot lives in
 * the contiguous aperture (0x8080C000), so the window has to cover it while
 * still refusing the MMIO apertures at 0xFDxxxxxx. */
static int fence_addr_mapped(uint32_t a)
{
    return a >= 0x00010000u && a < 0xC0000000u;
}

static void *dah_fence_thread(void *arg)
{
    (void)arg;
    int logged = 0;

    while (g_fence_run) {
        uint32_t dev = FENCE_MEM32(DAH_D3D_G_PDEVICE);
        if (fence_addr_mapped(dev)) {
            uint32_t want = FENCE_MEM32(dev + DAH_DEV_PROGRESS);
            uint32_t slot = FENCE_MEM32(dev + DAH_DEV_WBPTR);
            if (fence_addr_mapped(slot) && FENCE_MEM32(slot) != want) {
                if (logged < 5) {
                    fprintf(stderr, "  [FENCE] write-back @0x%08X: 0x%X -> 0x%X\n",
                            slot, FENCE_MEM32(slot), want);
                    fflush(stderr);
                    logged++;
                }
                FENCE_MEM32(slot) = want;
            }
        }
        usleep(200);
    }
    return NULL;
}

void dah_fence_emu_start(void)
{
    pthread_t t;
    const char *off = getenv("RECOMP_FENCE_EMU");

    /* Superseded by the back-end write semaphore below, which writes what the
     * title asked for instead of what its counter says. Opt-in now, kept only
     * as a fallback and for comparison runs. */
    if (!off || *off != '1') {
        fprintf(stderr, "  [FENCE] write-back mirroring off (superseded by the"
                " back-end semaphore; RECOMP_FENCE_EMU=1 to force)\n");
        return;
    }
    if (g_fence_run) return;

    g_fence_run = 1;
    if (pthread_create(&t, NULL, dah_fence_thread, NULL) != 0) {
        g_fence_run = 0;
        fprintf(stderr, "  [FENCE] could not start write-back thread\n");
        return;
    }
    pthread_detach(t);
    fprintf(stderr, "  [FENCE] write-back emulation active (D3D_g_pDevice @0x%08X)\n",
            DAH_D3D_G_PDEVICE);
    fflush(stderr);
}

/* ── NV2A back-end write semaphore ────────────────────────────────────
 *
 * D3D_BlockOnTime spins on a word in guest RAM that only the GPU writes:
 *
 *     edx = [dev+0x30];  esi = [dev+0x2C];  eax = esi - want
 *     do { ecx = [edx]; } while (eax < esi - ecx);     // until [edx] >= want
 *
 * Measured here (gdb, guest memory): dev = 0x1E8970, the word it polls is
 * 0x8080C000, it sat at 3, and the title wanted 5. Nothing moved it, so boot
 * stopped in D3D_KickOffAndWaitForIdle inside Direct3D_CreateDevice.
 *
 * The title already says what the value should be. Each kick ends with
 * NV097_BACK_END_WRITE_SEMAPHORE_RELEASE (subchannel 0, method 0x1D70)
 * carrying the value, preceded by NV097_SET_SEMAPHORE_OFFSET (0x1D6C) which
 * this title sets to 0 -- the first init pushbuffer (physical 0x80D000..
 * 0x80D280) ends `sub0 m=0x1D70 param=0x00000005`, which is exactly the 5 the
 * wait needed. Poking 5 into the word with gdb walked the guest straight on to
 * D3DDevice_SetRenderState_CullMode, so the wait and the release are the same
 * handshake seen from the two ends.
 *
 * The toolkit's pushbuffer executor already implements the release; it only
 * needs to be told where the semaphore lives, because on real hardware the
 * address comes from a DMA object the executor does not resolve through RAMIN
 * (see nv2a_backend.h). The device struct holds that pointer, and reading it
 * is title-specific, so it belongs here and not in the toolkit.
 *
 * This is deliberately not the mirror above: the value written is the title's
 * own release, in pushbuffer order, so the semaphore and the kick marker's
 * fence bits tell the same story. Mirroring the submitted counter instead is
 * what the toolkit's comment at nv2a_pb_exec_method warns about.
 *
 * Requires the executor, i.e. RECOMP_PB_EXEC; main.c turns it on.
 */

/* Where the title's BACK_END_WRITE_SEMAPHORE_RELEASE values have to land.
 * Declared rather than included: nv2a_backend.h is not on this target's
 * include path, same reason as g_xbox_mem_offset above. */
extern void nv2a_pb_set_semaphore_target(uint32_t guest_va);

#define DAH_DEV_SEM_PTR 0x30u   /* device field: pointer to the GPU's semaphore word */

static volatile int g_sem_run;

static void *dah_sem_thread(void *arg)
{
    uint32_t published = 0;
    uint32_t last_dev = 0;          /* 0 before the title creates the device */

    (void)arg;
    while (g_sem_run) {
        uint32_t dev = FENCE_MEM32(DAH_D3D_G_PDEVICE);
        if (dev != last_dev) {
            /* Worth a line: a device that appears and then disappears is
             * Direct3D_CreateDevice failing and cleaning up after itself,
             * which is a different bug from the one this thread fixes. */
            fprintf(stderr, "  [NV2A] D3D_g_pDevice = 0x%08X\n", dev);
            fflush(stderr);
            last_dev = dev;
        }
        if (fence_addr_mapped(dev)) {
            uint32_t sem = FENCE_MEM32(dev + DAH_DEV_SEM_PTR);
            if (sem != published && fence_addr_mapped(sem)) {
                published = sem;
                nv2a_pb_set_semaphore_target(sem);
                fprintf(stderr, "  [NV2A] back-end write semaphore -> 0x%08X"
                        " (device+0x%X)\n", sem, DAH_DEV_SEM_PTR);
                fflush(stderr);
            }
        }
        usleep(1000);
    }
    return NULL;
}

void dah_nv2a_sem_start(void)
{
    pthread_t t;

    if (g_sem_run) return;
    g_sem_run = 1;
    if (pthread_create(&t, NULL, dah_sem_thread, NULL) != 0) {
        g_sem_run = 0;
        fprintf(stderr, "  [NV2A] could not start the semaphore publisher;"
                " D3D fence waits will hang\n");
        return;
    }
    pthread_detach(t);
}
