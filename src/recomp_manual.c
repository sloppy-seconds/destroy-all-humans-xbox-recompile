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
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>   /* _exit */
#include <pthread.h>

#include "input/xinput_xbox.h"
#include "input/keyboard.h"

/* Guest memory access, for code that runs in place of a lifted function. */
#define DAH_MEM32(addr) (*(volatile uint32_t *)((uintptr_t)(uint32_t)(addr) + (uintptr_t)g_xbox_mem_offset))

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

extern __thread uint32_t g_eax;  /* RECOMP_TLS in recomp_types.h */
extern __thread uint32_t g_esp;   /* a plain extern here is a TLS/non-TLS
                                   * link mismatch once the symbol is used */
extern ptrdiff_t g_xbox_mem_offset;

/* ── Input: the title's own XInput ─────────────────────────── */

/*
 * Destroy All Humans! links the XDK's XInput statically. Its XInputGetState
 * lives at 0x002216B5 (XPP section) and reads a device object the console's USB
 * stack would have enumerated. Nothing enumerates here, so every poll reports
 * ERROR_DEVICE_NOT_CONNECTED -- 0x48F, which the lifted body sets into ebx on
 * its failure path -- and the title sits on PRESS START forever.
 *
 * Replace it with the toolkit's keyboard-as-pad, which is the pad a player on
 * this host actually has. RECOMP_KEYBOARD=1 turns the pad on; Enter is START.
 *
 * RECOMP_INPUT_TRACE=1 logs the first calls so the argument shapes can be
 * checked against a real run rather than inferred from the lift.
 */
#define DAH_XINPUT_GETSTATE_VA 0x002216B5u

int recomp_manual_override_count = 1;   /* read by RECOMP_ABI_CALL */
unsigned long recomp_manual_dispatch_calls;

static uint32_t g_dah_input_trace;
static uint32_t g_dah_input_calls;
static uint32_t g_dah_input_packet;
static uint32_t g_dah_input_prev;

static uint32_t g_dah_xio_open, g_dah_xio_close, g_dah_xio_set;

/* The chain that reaches XInputGetState is
 *   0x0005A468 -> 0x000F85D0 -> (tail) 0x000FFB50 -> 0x000FF520 -> XInputGetState
 * and only the first link is a RECOMP_ABI_CALL, so that is where the counter
 * goes: a zero here means the title's input poll is never entered at all.
 */
extern void sub_000F85D0(void);
extern void sub_000FF520(void);
extern void sub_000FF430(void);
extern void sub_000FF4F0(void);
extern void sub_000FFAF0(void);
static uint32_t g_dah_input_chain;
static uint32_t g_dah_c_ff520, g_dah_c_ff430, g_dah_c_ff4f0, g_dah_c_ffaf0;
#define DAH_WRAP(fn, ext, ctr) static void fn(void) { ctr++; ext(); }
DAH_WRAP(dah_wrap_ff520, sub_000FF520, g_dah_c_ff520)
/* sub_000FF430 walks the four ports and only opens the ones whose bit is set in
 * its first parameter, so the mask says whether the title ever asked for a pad.
 */
static void dah_wrap_ff430(void)
{
    g_dah_c_ff430++;
    fprintf(stderr, "[INPUT] input-init called once with port mask 0x%08X, second arg 0x%08X\n",
            DAH_MEM32(g_esp + 4), DAH_MEM32(g_esp + 8));
    fflush(stderr);
    sub_000FF430();
}
DAH_WRAP(dah_wrap_ff4f0, sub_000FF4F0, g_dah_c_ff4f0)
DAH_WRAP(dah_wrap_ffaf0, sub_000FFAF0, g_dah_c_ffaf0)
static void dah_count_input_chain(void)
{
    g_dah_input_chain++;
    sub_000F85D0();
}

/* Wrappers, not stubs: these are XPP entry points that clean their own
 * arguments, so a counter that merely returns corrupts the caller's stack.
 */
extern void XInputClose(void);
extern void XInputSetState(void);
static void dah_count_xinputclose(void)   { g_dah_xio_close++; XInputClose(); }
static void dah_count_xinputsetstate(void){ g_dah_xio_set++;   XInputSetState(); }

static void dah_input_report(void)
{
    if (getenv("RECOMP_INPUT_TRACE"))
        fprintf(stderr, "[INPUT] direct calls consulted the override table %lu times, "
                        "GetState=%u Open=%u Close=%u Set=%u chain=%u "
                        "ff520=%u ff430=%u ff4f0=%u ffaf0=%u\n",
                recomp_manual_dispatch_calls, g_dah_input_calls,
                g_dah_xio_open, g_dah_xio_close, g_dah_xio_set, g_dah_input_chain,
                g_dah_c_ff520, g_dah_c_ff430, g_dah_c_ff4f0, g_dah_c_ffaf0);
}

/* A run under `timeout` dies by signal, and atexit handlers do not run for a
 * signal death, so the counts would never print. Catch the two the harness
 * actually sends. */
static void dah_input_on_term(int sig)
{
    (void)sig;
    dah_input_report();
    _exit(0);
}

__attribute__((constructor)) static void dah_input_init(void)
{
    struct sigaction sa;
    g_dah_input_trace = getenv("RECOMP_INPUT_TRACE") ? 1u : 2u;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = dah_input_on_term;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
}

/* Diagnostic: SDL and the toolkit install their own signal handlers over the
 * one above, so a timed run needs another way to report. Remove with the trace.
 */
static void *dah_input_watch(void *arg)
{
    (void)arg;
    for (;;) {
        sleep(15);
        dah_input_report();
    }
    return NULL;
}

__attribute__((constructor)) static void dah_input_watch_init(void)
{
    pthread_t th;
    if (!getenv("RECOMP_INPUT_TRACE")) return;
    if (pthread_create(&th, NULL, dah_input_watch, NULL) == 0)
        pthread_detach(th);
}

static void dah_XInputGetState(void)
{
    uint32_t a0 = DAH_MEM32(g_esp + 4);
    uint32_t a1 = DAH_MEM32(g_esp + 8);

    if (!g_dah_input_trace) {
        g_dah_input_trace = getenv("RECOMP_INPUT_TRACE") ? 1u : 2u;
        atexit(dah_input_report);
    }

    /* Log before anything can return early, or a title that polls with the pad
     * off looks identical to one that never polls at all. */
    if (g_dah_input_trace == 1 && g_dah_input_calls < 8) {
        fprintf(stderr, "[INPUT] XInputGetState a0=0x%08X a1=0x%08X\n", a0, a1);
        fflush(stderr);
    }
    g_dah_input_calls++;

    XBOX_INPUT_STATE st;
    memset(&st, 0, sizeof st);
    if (!xbox_InputKeyboardPoll(&st)) {
        g_eax = 0x48F;                    /* ERROR_DEVICE_NOT_CONNECTED */
        return;
    }

    /* A packet number that never changes reads as "no new input" to a title
     * that diffs it, which is the usual XInput idiom. Bump it whenever the
     * digital mask moves.
     */
    if (st.Gamepad.wButtons != g_dah_input_prev) {
        g_dah_input_prev = st.Gamepad.wButtons;
        g_dah_input_packet++;
        if (g_dah_input_trace == 1)
            fprintf(stderr, "[INPUT] pad -> buttons=0x%04X packet=%u size=%u\n",
                    st.Gamepad.wButtons, g_dah_input_packet,
                    (unsigned)sizeof st.Gamepad);
    }
    st.dwPacketNumber = g_dah_input_packet;

    if (!a1) { g_eax = 0x48F; return; }
    DAH_MEM32(a1 + 0) = st.dwPacketNumber;
    memcpy((void *)((uintptr_t)(uint32_t)(a1 + 4) + (uintptr_t)g_xbox_mem_offset),
           &st.Gamepad, sizeof st.Gamepad);
    g_eax = 0;                            /* ERROR_SUCCESS */
    g_esp += 12;   /* lift: `ret 8` -- 4 + 8 */
}

/* XGetDeviceChanges(ctx, pA, pB) -- the title only opens a port this reports as
 * newly connected. With no USB stack there is never a change to report, so it
 * always returns zero, no port is opened, and no poll ever follows: that is the
 * whole reason PRESS START never reacts. Report port 0 appearing once, then
 * settle to "nothing changed" the way a real console does after enumeration.
 */
static uint32_t g_dah_dev_announced;
static void dah_XGetDeviceChanges(void)
{
    uint32_t p2 = DAH_MEM32(g_esp + 8);
    uint32_t p3 = DAH_MEM32(g_esp + 12);
    uint32_t mask = g_dah_dev_announced ? 0u : 1u;
    /* Which of the two out slots the caller actually reads is worth knowing once;
     * the lift says both, so both are written and the trace says which was which.
     */
    if (g_dah_input_trace == 1)
        fprintf(stderr, "[INPUT] XGetDeviceChanges slots p2=0x%08X p3=0x%08X mask=%u\n",
                p2, p3, mask);
    if (p2) DAH_MEM32(p2) = mask;
    if (p3) DAH_MEM32(p3) = mask;
    g_dah_dev_announced = 1;
    g_eax = mask;
    /* The XPP entry points clean their own arguments. Without this the caller
     * finds the argument slots still under its return address and reads the
     * pointers it pushed as if they were the mask it asked for.
     */
    g_esp += 16;   /* lift: `ret 12` -- 4 for the guest return address + 12 args */
}

/* XInputOpen(ctx, port, 0, 0) -> a handle, not a status. The caller stores the
 * result in the port slot and reads zero as absent: the open path skips a port
 * whose slot is already non-zero, and the poll path only calls XInputGetState
 * when the slot is non-zero. Returning S_OK in the usual sense therefore reads
 * as failure, which is exactly why no poll ever followed. Hand back a distinct
 * non-zero handle per port.
 */
static void dah_XInputOpen(void)
{
    uint32_t port = DAH_MEM32(g_esp + 8);
    if (g_dah_input_trace == 1)
        fprintf(stderr, "[INPUT] XInputOpen port %u -> handle 0x%08X\n",
                port, 0x2A000000u + port);
    g_eax = 0x2A000000u + port;
    g_esp += 20;   /* lift: `ret 16` -- 4 + 16 */
}

/* ── D3D_BlockOnTime (0x001DF560) ────────────────────────────
 *
 * The title's menu freezes in a busy loop. D3D_BlockOnTime calls
 * KeWaitForSingleObject on a KEVENT the XDK built inside guest memory; that
 * address is not a host handle, so the wait returns STATUS_UNSUCCESSFUL
 * (eax=C0000001) at once and the caller retries -- 331,568 calls in one run,
 * one core at 100%, no frames. The toolkit documents this exact shape, down
 * to the register and the "the menu froze" outcome, and offers an opt-in fix
 * (RECOMP_TITLE_KEVENTS). That switch kills the title at boot here, because
 * what sets the event on hardware is the graphics interrupt and no interrupt
 * is ever delivered. The same documentation says to bridge the entry point
 * that owns the wait rather than synthesise interrupts, which is this.
 *
 * Returning immediately is honest, not a stub: there is nothing to wait for.
 * The watchdog dump taken during the freeze showed the pushbuffer fully
 * drained -- NV2A USER PUT == GET -- so the executor had already consumed
 * everything the title submitted. A caught-up device is exactly the case this
 * call is allowed to return for.
 *
 * Disable with DAH_BLOCK_ON_TIME=0 to measure against the original.
 */
static void dah_D3D_BlockOnTime(void)
{
    static unsigned long calls;

    if (calls++ == 0)
        fprintf(stderr, "[DAH] D3D_BlockOnTime bridged: returning D3D_OK, "
                        "the executor is already drained\n");
    g_eax = 0;             /* D3D_OK */
    g_esp += 12;           /* lift: `ret 8` -- 4 + 8 */
}

static int dah_block_on_time_enabled(void)
{
    static int v = -1;

    if (v < 0) {
        const char *e = getenv("DAH_BLOCK_ON_TIME");
        v = !(e && *e == '0');
    }
    return v;
}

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
    /* Diagnostic: is any link of the title's input chain reached at all? */
    switch (xbox_va) {
    case 0x000F85D0u: return dah_count_input_chain;
    case 0x000FF520u: return dah_wrap_ff520;
    case 0x000FF430u: return dah_wrap_ff430;
    case 0x000FF4F0u: return dah_wrap_ff4f0;
    case 0x000FFAF0u: return dah_wrap_ffaf0;
    case 0x00221584u: return dah_XGetDeviceChanges;
    case 0x00221653u: return dah_XInputOpen;
    case 0x002216A9u: return dah_count_xinputclose;
    case 0x00221728u: return dah_count_xinputsetstate;
    default: break;
    }
    if (xbox_va == DAH_XINPUT_GETSTATE_VA) return dah_XInputGetState;
    if (xbox_va == 0x001DF560u && dah_block_on_time_enabled())
        return dah_D3D_BlockOnTime;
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
    /* The macro pushes the guest return address before dispatching, and only
     * pops it after this call, so [g_esp] right now is the guest VA of the
     * call site. Without it the line says "a null pointer was called"
     * somewhere in 431M calls; with it it names the call, and a null vtable
     * slot is nearly always one uninitialised structure away. */
    fprintf(stderr, "[ICALL] target 0x%08X is not code -- skipped %llu time(s) "
                    "(null or wild function pointer, at call #%llu) "
                    "caller=0x%08X esp=0x%08X\n",
            va, (unsigned long long)hits[i],
            (unsigned long long)g_icall_count,
            DAH_MEM32(g_esp), g_esp);
    /* And a shallow scan of the guest stack for anything that looks like a
     * return address, because one caller is often a leaf helper and the frame
     * above it is the interesting one. */
    {
        fprintf(stderr, "[ICALL]   stack:");
        for (uint32_t off = 0; off <= 64; off += 4) {
            uint32_t w = DAH_MEM32(g_esp + off);
            if (w >= 0x00010000u && w < 0x00280000u)
                fprintf(stderr, " 0x%08X", w);
        }
        fprintf(stderr, "\n");
    }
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

void dah_nv2a_ram_ack_start(void);

static void *dah_sem_thread(void *arg)
{
    uint32_t published = 0;
    uint32_t last_dev = 0;          /* 0 before the title creates the device */

    (void)arg;
    while (g_sem_run) {
        static int ack_started;
        if (!ack_started) { ack_started = 1; dah_nv2a_ram_ack_start(); }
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

/*
 * RAM-resident GPU handshake, opt-in via DAH_RAM_ACK=<guest_va>[:expect].
 *
 * The toolkit's NV2A_ACK table clears busy bits in NV2A aperture registers from a
 * thread, on the grounds that on hardware the GPU clears them asynchronously and
 * the emulation layer really does the work. Destroy All Humans! has the same
 * handshake in contiguous RAM: the D3D runtime stores a state marker at
 * struct+0x810 and spins for 0 (post site 0x001F0734). NV2A_ACK is keyed by
 * aperture offset, so it cannot express a RAM address.
 *
 * Off unless named, and deliberately not clever: clearing a handshake word is only
 * honest when the work it stands for is actually completed, so this exists to test
 * that, not to assume it. Point it at an address the watchdog named and watch
 * whether the title advances or corrupts.
 */
#define DAH_RAM_ACK_MAX 4
static struct {
    uint32_t va;
    uint32_t expect;   /* clear when the word equals this */
} g_ram_ack[DAH_RAM_ACK_MAX];
static int g_ram_ack_n;
static volatile int g_ram_ack_run;

static void *dah_ram_ack_thread(void *arg)
{
    unsigned long hits = 0;
    int i;

    (void)arg;
    while (g_ram_ack_run) {
        /* Same guard the fence thread uses. Without it this thread can run before
         * g_xbox_mem_offset is set, and then (uint32_t)va + 0 dereferences the raw
         * guest address as a host pointer and faults -- which is exactly the
         * SIGSEGV at this line, in a thread whose whole job is watching. */
        if (!g_xbox_mem_offset) {
            usleep(200);
            continue;
        }
        for (i = 0; i < g_ram_ack_n; i++) {
            if (!fence_addr_mapped(g_ram_ack[i].va))
                continue;
            if (FENCE_MEM32(g_ram_ack[i].va) == g_ram_ack[i].expect) {
                FENCE_MEM32(g_ram_ack[i].va) = 0;
                if (++hits <= 8)
                    fprintf(stderr, "  [RAMACK] cleared 0x%08X (hit %lu)\n",
                            g_ram_ack[i].va, hits);
                fflush(stderr);
            }
        }
        usleep(200);
    }
    return NULL;
}

void dah_nv2a_ram_ack_start(void)
{
    const char *e = getenv("DAH_RAM_ACK");
    pthread_t t;

    if (!e || !*e) return;
    /* "0x80774810:3,0xdeadbeef" -- comma separated, expect defaults to any
     * non-zero value the first time it is seen if omitted. */
    while (*e && g_ram_ack_n < DAH_RAM_ACK_MAX) {
        uint32_t va, expect = 0;
        char *end;
        int have;

        va = (uint32_t)strtoul(e, &end, 0);
        have = (end != e);
        e = end;
        if (*e == ':') {
            e++;
            expect = (uint32_t)strtoul(e, &end, 0);
            e = end;
        } else {
            expect = 1;
        }
        if (!have || !va) break;
        g_ram_ack[g_ram_ack_n].va = va;
        g_ram_ack[g_ram_ack_n].expect = expect;
        fprintf(stderr, "  [RAMACK] watching 0x%08X for %u -> 0\n", va, expect);
        g_ram_ack_n++;
        if (*e == ',') e++;
        else break;
    }
    if (!g_ram_ack_n) return;
    g_ram_ack_run = 1;
    if (pthread_create(&t, NULL, dah_ram_ack_thread, NULL) != 0) {
        g_ram_ack_run = 0;
        fprintf(stderr, "  [RAMACK] could not start the ack thread\n");
        return;
    }
    pthread_detach(t);
}
