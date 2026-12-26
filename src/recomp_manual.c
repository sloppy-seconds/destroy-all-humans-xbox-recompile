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
#define DAH_MEM8(addr) (*(volatile uint8_t *)((uintptr_t)(uint32_t)(addr) + (uintptr_t)g_xbox_mem_offset))

extern ptrdiff_t g_xbox_mem_offset;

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
extern __thread uint32_t g_ecx;  /* RECOMP_TLS in recomp_types.h */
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
static XBOX_GAMEPAD g_dah_input_prev_full;

int dah_route_pad(uint16_t *buttons, uint8_t analog[8], int16_t sticks[4]);
void dah_route_record(uint16_t buttons, const uint8_t analog[8], const int16_t sticks[4]);
#include "dah_vr_input.h"   /* DAH_VR_INPUT: Touch controllers; off by default */

/* Whether a pad state shows any input. The SDL3 backend rests the Y thumbs at
 * -1 (it inverts the axis with -1 - v), so a resting pad is not all-zero. */
static int dah_pad_active(const XBOX_INPUT_STATE *s)
{
    const XBOX_GAMEPAD *g = &s->Gamepad;
    if (g->wButtons) return 1;
    for (int i = 0; i < 8; i++)
        if (g->bAnalogButtons[i]) return 1;
    if (g->sThumbLX || g->sThumbRX) return 1;
    if (g->sThumbLY && g->sThumbLY != -1) return 1;
    if (g->sThumbRY && g->sThumbRY != -1) return 1;
    return 0;
}

/* Port the live pad was last seen on. A Sunshine host exposes one virtual pad
 * per session and SDL assigns port 0 to whichever enumerated first, which is
 * not necessarily the one the player's client feeds -- reading port 0 alone
 * then plays a silent pad while the keyboard (merged onto port 0) keeps
 * working. Sticky so a lull between presses does not flip the port mid-move. */
static int g_dah_pad_sel;

static void dah_XInputGetState(void)
{
    uint32_t a0 = DAH_MEM32(g_esp + 4);
    uint32_t a1 = DAH_MEM32(g_esp + 8);

    if (!g_dah_input_trace)
        g_dah_input_trace = getenv("RECOMP_INPUT_TRACE") ? 1u : 2u;

    /* Log before anything can return early, or a title that polls with the pad
     * off looks identical to one that never polls at all. */
    if (g_dah_input_trace == 1 && g_dah_input_calls < 8) {
        fprintf(stderr, "[INPUT] XInputGetState a0=0x%08X a1=0x%08X\n", a0, a1);
        fflush(stderr);
    }
    g_dah_input_calls++;

    XBOX_INPUT_STATE st;
    memset(&st, 0, sizeof st);
    int16_t route_sticks[4];
    int from_route = dah_route_pad(&st.Gamepad.wButtons, st.Gamepad.bAnalogButtons,
                                   route_sticks);
    int from_vr = from_route ? 0 : dah_vr_input_pad(&st.Gamepad.wButtons,
                                                    st.Gamepad.bAnalogButtons, route_sticks);
    if (from_vr) {
        /* Not connected (2): the player may have a gamepad in hand instead. */
        if (from_vr == 1 || xbox_InputGetState(0, &st) != 0) {
            st.Gamepad.sThumbLX = route_sticks[0];
            st.Gamepad.sThumbLY = route_sticks[1];
            st.Gamepad.sThumbRX = route_sticks[2];
            st.Gamepad.sThumbRY = route_sticks[3];
        }
    } else if (from_route) {
        st.Gamepad.sThumbLX = route_sticks[0];
        st.Gamepad.sThumbLY = route_sticks[1];
        st.Gamepad.sThumbRX = route_sticks[2];
        st.Gamepad.sThumbRY = route_sticks[3];
        /* DAH_ROUTE (src/dah_route.c): scripted, timed by the frame counter.
         * Bump the packet on any change, analog buttons included. */
        static XBOX_GAMEPAD prev;
        if (memcmp(&prev, &st.Gamepad, sizeof prev) != 0) {
            prev = st.Gamepad;
            g_dah_input_packet++;
        }
        g_dah_input_prev = st.Gamepad.wButtons;
        g_dah_input_prev_full = st.Gamepad;
    } else {
        /* The toolkit's own reader: a real SDL gamepad when one is open, falling back to
         * the keyboard for port 0. xbox_InputKeyboardPoll alone never sets the thumbsticks
         * (keyboard.c has no stick code at all), so live play could not move the character
         * - and stick magnitude is exactly what distinguishes walk from run.
         *
         * Read both ports and follow the one that moves. Keyboard arrives through
         * port 0's merge, so a key press keeps port 0 selected even when a second,
         * idle pad is open. */
        XBOX_INPUT_STATE st1;
        memset(&st1, 0, sizeof st1);
        int ok0 = xbox_InputGetState(0, &st) == 0;
        int ok1 = xbox_InputGetState(1, &st1) == 0;
        if (ok0 && ok1) {
            int a0 = dah_pad_active(&st), a1 = dah_pad_active(&st1);
            if (a1 && !a0) g_dah_pad_sel = 1;
            else if (a0 && !a1) g_dah_pad_sel = 0;
        } else if (ok1 && !ok0) g_dah_pad_sel = 1;
        else if (ok0 && !ok1) g_dah_pad_sel = 0;
        if (g_dah_pad_sel == 1 && ok1)
            st = st1;
        else if (!ok0) {
            g_eax = 0x48F;                /* ERROR_DEVICE_NOT_CONNECTED */
            return;
        }
    }

    /* A packet number that never changes reads as "no new input" to a title
     * that diffs it, which is the usual XInput idiom. Bump it on any change
     * to the pad struct: the SDL3 backend carries face buttons and triggers
     * in bAnalogButtons and stick motion in the thumbs, none of which move
     * wButtons, so a wButtons-only diff silently drops them. Real XInput
     * bumps the packet for any change.
     */
    if (memcmp(&g_dah_input_prev_full, &st.Gamepad, sizeof st.Gamepad) != 0) {
        g_dah_input_prev_full = st.Gamepad;
        g_dah_input_prev = st.Gamepad.wButtons;
        g_dah_input_packet++;
        if (g_dah_input_trace == 1)
            fprintf(stderr, "[INPUT] pad -> buttons=0x%04X a=%u b=%u lx=%d ly=%d packet=%u\n",
                    st.Gamepad.wButtons, st.Gamepad.bAnalogButtons[0],
                    st.Gamepad.bAnalogButtons[1],
                    st.Gamepad.sThumbLX, st.Gamepad.sThumbLY,
                    g_dah_input_packet);
    }
    /* DAH_ROUTE_RECORD: capture the live pad as a route file, so a human session can
     * be replayed deterministically against a trace. Only when the route is not already
     * driving - recording a replay would just re-emit the replay. */
    if (!from_route) {
        const int16_t th[4] = { (int16_t)st.Gamepad.sThumbLX, (int16_t)st.Gamepad.sThumbLY,
                                (int16_t)st.Gamepad.sThumbRX, (int16_t)st.Gamepad.sThumbRY };
        dah_route_record(st.Gamepad.wButtons, st.Gamepad.bAnalogButtons, th);
    }
    st.dwPacketNumber = g_dah_input_packet;

    if (!a1) { g_eax = 0x48F; return; }
    DAH_MEM32(a1 + 0) = st.dwPacketNumber;
    memcpy((void *)((uintptr_t)(uint32_t)(a1 + 4) + (uintptr_t)g_xbox_mem_offset),
           &st.Gamepad, sizeof st.Gamepad);
    g_eax = 0;                            /* ERROR_SUCCESS */
    g_esp += 12;   /* lift: `ret 8` -- 4 + 8 */
}

/* XInputSetState(handle, feedback) with DAH_VR_INPUT: keep the motor speeds for the headset
 * side (dah_vr_get_motors). The feedback's status word is what 0xFF520 waits on (0x3E5,
 * pending); the speeds are at +0x42 and +0x44, and it calls only when one was set. */
static void dah_XInputSetState(void)
{
    uint32_t fb = DAH_MEM32(g_esp + 8);
    uint16_t speed[2];

    memcpy(speed, (const void *)((uintptr_t)(uint32_t)(fb + 0x42) + (uintptr_t)g_xbox_mem_offset),
           sizeof speed);
    if (g_dah_input_trace == 1) {
        static uint16_t last[2];
        if (memcmp(last, speed, sizeof last) != 0) {
            memcpy(last, speed, sizeof last);
            fprintf(stderr, "[INPUT] motors left=%u right=%u\n", speed[0], speed[1]);
        }
    }
    dah_vr_set_motors(speed[0], speed[1]);
    DAH_MEM32(fb) = 0;
    g_eax = 0;                            /* ERROR_SUCCESS */
    g_esp += 12;   /* lift: `ret 8` */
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
recomp_func_t dah_readable_lookup(uint32_t va);   /* src/readable/registry.c */
recomp_func_t dah_capture_lookup(uint32_t va);    /* src/dah_capture.c: DAH_CAPTURE */
int dah_lua_selftest_armed(void);                 /* src/dah_lua_selftest.c */
void dah_lua_selftest_open(void);
int dah_lua_eval_armed(void);                     /* src/dah_lua_eval.c */
void dah_lua_eval_ccall(void);
void dah_lua_eval_frame(void);
int dah_lua_trace_armed(void);                    /* src/dah_lua_trace.c */
void dah_lua_trace_ccall(void);
void dah_lua_trace_call(void);
void dah_lua_trace_objcall(void);
void dah_lua_trace_guievent(void);
void dah_lua_trace_inputcall(void);
void dah_lua_trace_guicall(void);
void dah_lua_trace_frame(void);
void dah_lua_trace_group(void);
int dah_scene_trace_armed(void);                  /* src/dah_scene_trace.c */
void dah_scene_trace_draw(void);
void dah_scene_trace_lod(void);
void dah_scene_trace_mesh(void);
void dah_scene_trace_matload(void);
void dah_scene_trace_object(void);
void dah_scene_trace_clip(void);
void dah_scene_trace_play(void);
void dah_scene_trace_ctl(void);
void dah_scene_trace_anim(void);
void dah_scene_trace_pair(void);
void dah_scene_trace_vis(void);
void dah_scene_trace_layer(void);

void dah_coverage_hit(uint32_t va);
int dah_vr_armed(void);                            /* src/dah_vr_view.c */
void dah_vr_begin_frame(void);
void dah_vr_sphere_test(void);
void dah_vr_view_setup(void);
void dah_vr_project_point(void);

/* ── Waiting for the GPU's visibility test ─────────────────── */

/* Each frame the render-command loop 0xEA0D0 asks for a visibility test's result
 * again and again until the GPU has written it, which paced drawing does near
 * the end of the frame. On the console that poll cost nothing; here it kept one
 * core fully busy (87% of the main thread, farm_jetpack). Same calls, same
 * answers: after some polls without one, sleep a little before the next.
 * DAH_VIS_SPIN=1 polls without a pause, as before. */
#define D3DERR_TESTINCOMPLETE 0x88760828u
#define VIS_POLLS_BEFORE_SLEEP 50
#define VIS_SLEEP_US 100

extern void D3DDevice_GetVisibilityTestResult(void);
int dah_gpu_app_hidden(void);          /* src/dah_gpu_sdl3.c */

#if !defined(__EMSCRIPTEN__)
static void dah_visibility_result(void)
{
    static __thread int polls;
    static int spin = -1;

    if (dah_gpu_app_hidden()) {
        /* The app is in the background (Android) or the headset is off: hold the
         * game here, between two of its frames. Its other threads idle. */
        fprintf(stderr, "[PAUSE] in the background: the game waits\n");
        while (dah_gpu_app_hidden())
            usleep(20000);
        fprintf(stderr, "[PAUSE] back\n");
    }
    D3DDevice_GetVisibilityTestResult();
    if (g_eax != D3DERR_TESTINCOMPLETE) {
        polls = 0;
        return;
    }
    if (spin < 0) {
        const char *e = getenv("DAH_VIS_SPIN");
        spin = e && *e && *e != '0';
    }
    if (!spin && ++polls > VIS_POLLS_BEFORE_SLEEP)
        usleep(VIS_SLEEP_US);
}
#endif

/* VR's optional on-foot pitch limit belongs after FOLLOW's own input step: its
 * lock-on pull and stick update happen inside 0x4E960. In shadow mode leave the
 * readable/lifted pair untouched; in on/off mode call the selected original first. */
extern void sub_0004E960(void);
static void dah_vr_pitch_control_step(void)
{
    uint32_t control = g_ecx;
    recomp_func_t original = dah_readable_lookup(0x0004E960u);

    if (original)
        original();
    else
        sub_0004E960();
    dah_vr_input_limit_control(control);
}

static int dah_vr_pitch_wrapper_mode(void)
{
    const char *mode = getenv("DAH_READABLE");
    return !mode || !*mode || strcmp(mode, "off") == 0 || strcmp(mode, "0") == 0 ||
           strcmp(mode, "on") == 0;
}

recomp_func_t recomp_lookup_manual(uint32_t xbox_va)
{
    dah_coverage_hit(xbox_va);   /* DAH_COVERAGE=<file>; one branch when off */
    {
        recomp_func_t c = dah_capture_lookup(xbox_va);   /* DAH_CAPTURE; off: NULL */
        if (c) return c;
    }
    if (xbox_va == 0x0004E960u && dah_vr_pitch_limit_on() && dah_vr_pitch_wrapper_mode())
        return dah_vr_pitch_control_step;
    /* Readable C versions of routines (DAH_READABLE=shadow|on); off by default. */
    {
        recomp_func_t r = dah_readable_lookup(xbox_va);
        if (r) return r;
    }
    switch (xbox_va) {
    case 0x00221584u: return dah_XGetDeviceChanges;
    case 0x00221653u: return dah_XInputOpen;
    default: break;
    }
    if (xbox_va == DAH_XINPUT_GETSTATE_VA) return dah_XInputGetState;
#if !defined(__EMSCRIPTEN__)
    if (xbox_va == 0x001DA880u) return dah_visibility_result;
#endif
    /* DAH_STEREO, DAH_VR_WIDEN, DAH_XR: note the camera as each frame begins. */
    if (xbox_va == 0x000E0A40u && dah_vr_armed()) return dah_vr_begin_frame;
    if (xbox_va == 0x000DFED0u && dah_vr_armed()) return dah_vr_sphere_test;
    if (xbox_va == 0x000E9920u && dah_vr_armed()) return dah_vr_view_setup;
    if (xbox_va == 0x000E1660u && dah_vr_armed()) return dah_vr_project_point;
    if (xbox_va == 0x00221728u && dah_vr_input_on()) return dah_XInputSetState;
    /* Debug only: DAH_LUA_SELFTEST=<dir> runs Lua test chunks through the lifted
     * VM at the game's first lua_open (docs/lua-vm-validation.md). */
    if (xbox_va == 0x00192480u && dah_lua_selftest_armed()) return dah_lua_selftest_open;
    /* Debug only: DAH_LUA_EVAL=<loop>:<file>;... runs Lua chunks in the game's
     * script state at route loops (src/dah_lua_eval.c). Takes the two routines
     * DAH_LUA_TRACE also hooks; with both set it chains to the trace's hooks. */
    if ((xbox_va == 0x00192850u || xbox_va == 0x000DB450u) && dah_lua_eval_armed())
        return xbox_va == 0x00192850u ? dah_lua_eval_ccall : dah_lua_eval_frame;
    /* Debug only: DAH_LUA_TRACE=<file> logs every binding call from Lua. */
    if ((xbox_va == 0x00192850u || xbox_va == 0x000DB450u || xbox_va == 0x000DC160u
         || xbox_va == 0x00139210u || xbox_va == 0x0006DD60u || xbox_va == 0x000F8E50u
         || xbox_va == 0x000FDFD0u || xbox_va == 0x000FD8F0u)
        && dah_lua_trace_armed())
        return xbox_va == 0x00192850u ? dah_lua_trace_ccall
             : xbox_va == 0x0006DD60u ? dah_lua_trace_objcall
             : xbox_va == 0x000FDFD0u ? dah_lua_trace_guievent
             : xbox_va == 0x000FD8F0u ? dah_lua_trace_inputcall
             : xbox_va == 0x000F8E50u ? dah_lua_trace_guicall
             : xbox_va == 0x00139210u ? dah_lua_trace_call
             : xbox_va == 0x000DB450u ? dah_lua_trace_frame : dah_lua_trace_group;
    /* Debug only: DAH_SCENE_TRACE=<file> logs what the mesh draw method is given. */
    if ((xbox_va == 0x000E6E20u || xbox_va == 0x000F6F70u || xbox_va == 0x000EFF80u
         || xbox_va == 0x000E01B0u || xbox_va == 0x000AAE80u || xbox_va == 0x000CC780u
         || xbox_va == 0x000FAF70u || xbox_va == 0x00108EA0u || xbox_va == 0x000AAFF0u
         || xbox_va == 0x00065630u || xbox_va == 0x0007DDE0u || xbox_va == 0x00057C10u) && dah_scene_trace_armed())
        return xbox_va == 0x000E6E20u ? dah_scene_trace_draw
             : xbox_va == 0x000F6F70u ? dah_scene_trace_lod
             : xbox_va == 0x000EFF80u ? dah_scene_trace_mesh
             : xbox_va == 0x000E01B0u ? dah_scene_trace_matload
             : xbox_va == 0x000CC780u ? dah_scene_trace_clip
             : xbox_va == 0x000FAF70u ? dah_scene_trace_play
             : xbox_va == 0x00108EA0u ? dah_scene_trace_ctl
             : xbox_va == 0x0007DDE0u ? dah_scene_trace_anim
             : xbox_va == 0x00057C10u ? dah_scene_trace_pair
             : xbox_va == 0x000AAFF0u ? dah_scene_trace_vis
             : xbox_va == 0x00065630u ? dah_scene_trace_layer : dah_scene_trace_object;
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

/* ── Guest D3D device helpers (shared by the semaphore and RAM-ack threads) ──
 *
 * Title-specific: D3D_g_pDevice is at 0x1E8968 in this XBE, named by
 * XbSymbolDatabase. That is why this lives in the project and not the toolkit.
 */
#define FENCE_MEM32(addr) (*(volatile uint32_t *)((uintptr_t)(uint32_t)(addr) + g_xbox_mem_offset))
#define DAH_D3D_G_PDEVICE  0x1E8968u   /* D3D_g_pDevice: pointer to device obj */

/* MEM32 adds g_xbox_mem_offset to whatever it is handed, so an unmapped
 * address segfaults instead of failing politely. The semaphore lives in the
 * contiguous aperture, so the window has to cover it while still refusing the
 * MMIO apertures at 0xFDxxxxxx. */
static int fence_addr_mapped(uint32_t a)
{
    return a >= 0x00010000u && a < 0xC0000000u;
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


extern int xbox_KeSetGuestEvent(uint32_t guest_va);
extern void xbox_KeTitleEventAllow(uint32_t guest_va);
typedef void (*dah_swmethod_fn)(uint32_t, uint32_t);
extern void nv2a_pb_set_swmethod_hook(dah_swmethod_fn fn);

#define DAH_DEV_BLOCK_EVENT 0x1DCCu   /* device field: BlockOnTime's KEVENT */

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
            /* BlockOnTime's event is set by dah_d3d_swmethod, so its wait
             * can block for real. Only this one: D3D's other self-built
             * events (the vblank one at +0x1DBC) have no setter yet and
             * would hang instead of failing at once. */
            if (fence_addr_mapped(dev) && !getenv("DAH_NO_SWMETHOD"))
                xbox_KeTitleEventAllow(dev + DAH_DEV_BLOCK_EVENT);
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

/* D3D software method 5: wake D3D_BlockOnTime's far-path sleep.
 *
 * D3D_BlockOnTime (0x001DF560), finding the GPU more than 8 KB behind the fence
 * it wants, patches NO_OPERATION(5) into the pushbuffer at that fence and sleeps
 * in KeWaitForSingleObject(device+0x1DCC) (loc_001DF6B4: `esi += 0x1DCC`, then
 * the wait, retried while it fails). On the console the GPU traps that NOP and
 * D3D's interrupt handler sets the event. Nothing raised it here, so the title
 * retried a failing wait forever -- the 11-30 menu freeze, and the reason the
 * D3D_BlockOnTime override existed (docs/fresh-eyes-review.md).
 *
 * The executor calls this when it reaches the NOP, after every command and
 * semaphore release before it, which is when the console's trap fires. The
 * wait only blocks for real with RECOMP_TITLE_KEVENTS=1 (the event is one D3D
 * built itself); without it the wait still fails at once, as before. After it
 * wakes, D3D_BlockOnTime still spins on the semaphore reaching the fence
 * (loc_001DF697), so waking it early cannot let it run ahead. */
static volatile unsigned long g_swm5_set, g_swm5_miss;

static void dah_d3d_swmethod(uint32_t subch, uint32_t param)
{
    uint32_t dev;

    (void)subch;
    if ((param & 0x1Fu) != 5u)
        return;                       /* 1 is the swap: the flip hold's */
    dev = FENCE_MEM32(DAH_D3D_G_PDEVICE);
    if (!fence_addr_mapped(dev))
        return;
    if (xbox_KeSetGuestEvent(dev + DAH_DEV_BLOCK_EVENT)) {
        if (g_swm5_set++ < 3) {
            fprintf(stderr, "  [NV2A] software method 5 (param 0x%08X): set"
                    " BlockOnTime event 0x%08X\n", param,
                    dev + DAH_DEV_BLOCK_EVENT);
            fflush(stderr);
        }
    } else if (g_swm5_miss++ < 3) {
        fprintf(stderr, "  [NV2A] software method 5: event 0x%08X not a known"
                " event (RECOMP_TITLE_KEVENTS=1?)\n", dev + DAH_DEV_BLOCK_EVENT);
        fflush(stderr);
    }
}

void dah_nv2a_sem_start(void)
{
    pthread_t t;

    if (g_sem_run) return;
    /* DAH_NO_SWMETHOD=1 leaves software methods inert, as before, for A/B. */
    if (!getenv("DAH_NO_SWMETHOD"))
        nv2a_pb_set_swmethod_hook(dah_d3d_swmethod);
    g_sem_run = 1;
    if (pthread_create(&t, NULL, dah_sem_thread, NULL) != 0) {
        g_sem_run = 0;
        fprintf(stderr, "  [NV2A] could not start the semaphore publisher;"
                " D3D fence waits will hang\n");
        return;
    }
    pthread_detach(t);
}
