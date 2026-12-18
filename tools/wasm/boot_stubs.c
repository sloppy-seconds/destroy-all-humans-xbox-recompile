/* The host front ends the headless wasm build leaves out (tools/wasm_boot_build.sh,
 * issue 052), and what each answers. Every answer is the one a native *headless*
 * run gets (RECOMP_HEADLESS=1, no window, no GPU draw path), so the game sees the
 * same thing in both.
 *
 *   SDL3 audio out (apu_sdl3.c)     the dummy device a headless native run opens:
 *                                   48 kHz stereo s16, the same buffer size and
 *                                   count, drained one device buffer per period
 *                                   against the wall clock; in the browser the
 *                                   page's AudioWorklet plays the same samples
 *                                   and is the device while it runs
 *   SDL3 GPU window (dah_gpu_sdl3.c) not started: DAH_GPU_SDL3 is unset headless,
 *                                   so start returns at once and the guest runs on
 *                                   the calling thread; dah_gpu_flips stays 0
 *   intro movie (dah_intro.c)       not played: RECOMP_HEADLESS skips it
 *   SDL3 pads (xinput_sdl3.c)       no pad open: port 0 is the keyboard's, as
 *                                   natively (RECOMP_KEYBOARD, no window to type
 *                                   into), the others absent; a route (DAH_ROUTE)
 *                                   drives input as natively
 *   sysinfo (win32_compat.c)        4 GB free: MmQueryStatistics then reports
 *                                   TotalPhysicalPages / 2, as on any native host
 *                                   with more than 64 MB free
 */
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <pthread.h>
#include <sys/sysinfo.h>

/* ── audio: SDL3's dummy device ─────────────────────────────────────────── */

#define SDLA_SAMPLE_RATE 48000
static pthread_mutex_t s_audio = PTHREAD_MUTEX_INITIALIZER;
static int s_audio_on, s_buf_samples = 512, s_num_bufs = 4, s_frames_written, s_dry;
static unsigned s_underruns;
static uint64_t s_queued_total, s_pulled_total;   /* sample frames */
static int64_t s_next_pull_us, s_period_us;

static int64_t now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static int env_int(const char *name, int def, int lo, int hi)
{
    const char *e = getenv(name);
    int v = e ? atoi(e) : def;
    return v < lo || v > hi ? def : v;
}

/* The browser's speaker. Every block the APU submits is also copied into this ring
 * in guest memory, which the page's AudioWorklet (web/render/src/audioOut.ts) plays:
 * w counts the sample frames written, r the frames the worklet has taken, both mod
 * 2^32. The worklet takes up to one render quantum a call, pads a short ring with
 * silence and does not owe the shortfall, as the dummy device below does.
 * While the worklet is taking samples (r moved within the last 100 ms) it is the
 * device: the frames played are r, on the audio clock. Otherwise (no page, sound
 * not started yet, a suspended tab) the dummy device's wall-clock pull stands in,
 * so the game is paced exactly as before. */
#define WA_RING 16384                       /* frames, a power of two: 341 ms */
static struct {
    volatile uint32_t w, r, rate, size;
    int16_t data[WA_RING * 2];
} s_web_audio = { 0, 0, SDLA_SAMPLE_RATE, WA_RING, { 0 } };
static uint32_t s_wa_last_r;
static int64_t s_wa_last_r_us;
uint32_t dah_web_audio_addr(void) { return (uint32_t)(uintptr_t)&s_web_audio; }

/* The device pulls one buffer each period, whatever the stream holds: a short
 * stream is padded with silence and the shortfall is not owed later. */
static void audio_advance(void)
{
    int64_t t = now_us();
    uint32_t r = s_web_audio.r;
    if (r != s_wa_last_r) { s_wa_last_r = r; s_wa_last_r_us = t; }
    if (s_wa_last_r_us && t - s_wa_last_r_us < 100000) {
        uint32_t behind = (uint32_t)s_queued_total - r;    /* frames the worklet holds */
        uint64_t played = behind > s_queued_total ? 0 : s_queued_total - behind;
        if (behind <= WA_RING && played > s_pulled_total) s_pulled_total = played;
        s_next_pull_us = t + s_period_us;                   /* no catch-up burst if it stops */
        return;
    }
    while (t >= s_next_pull_us) {
        uint64_t avail = s_queued_total - s_pulled_total;
        s_pulled_total += avail < (uint64_t)s_buf_samples ? avail : (uint64_t)s_buf_samples;
        s_next_pull_us += s_period_us;
    }
}

int xa2_init(void)
{
    if (s_audio_on) return 1;
    s_buf_samples = env_int("RECOMP_AUDIO_BUF_SAMPLES", 512, 128, 4096);
    s_num_bufs = env_int("RECOMP_AUDIO_BUF_COUNT", 4, 2, 8);
    s_period_us = (int64_t)s_buf_samples * 1000000 / SDLA_SAMPLE_RATE;
    s_next_pull_us = now_us() + s_period_us;
    s_audio_on = 1;
    fprintf(stderr, "[SDL3] audio initialized: driver dummy (wasm: %d Hz stereo 16-bit,"
                    " %d x %d-sample buffers) [the page plays it once started, else silent]\n",
            SDLA_SAMPLE_RATE, s_num_bufs, s_buf_samples);
    return 1;
}
void xa2_shutdown(void) { s_audio_on = 0; }
int xa2_is_active(void) { return s_audio_on; }
int xa2_submit_samples(const int16_t *samples, int num_samples)
{
    if (!s_audio_on || num_samples <= 0) return 0;
    pthread_mutex_lock(&s_audio);
    audio_advance();
    {
        uint32_t w = s_web_audio.w;
        for (int i = 0; i < num_samples; i++) {
            uint32_t at = (w + (uint32_t)i) & (WA_RING - 1);
            s_web_audio.data[at * 2]     = samples[i * 2];
            s_web_audio.data[at * 2 + 1] = samples[i * 2 + 1];
        }
        __atomic_store_n(&s_web_audio.w, w + (uint32_t)num_samples, __ATOMIC_RELEASE);
    }
    s_queued_total += (uint64_t)num_samples;
    s_frames_written++;
    pthread_mutex_unlock(&s_audio);
    return 1;
}
int xa2_get_buffer_size(void) { return s_buf_samples; }
int xa2_get_buffer_count(void) { return s_num_bufs; }
int xa2_queued_samples(void)
{
    uint64_t q;
    if (!s_audio_on) return 0;
    pthread_mutex_lock(&s_audio);
    audio_advance();
    q = s_queued_total - s_pulled_total;
    if (q == 0 && s_frames_written > 0) {
        if (!s_dry) { s_dry = 1; s_underruns++; }
    } else {
        s_dry = 0;
    }
    pthread_mutex_unlock(&s_audio);
    return (int)q;
}
void xa2_expect_drain(void) { s_dry = 1; }
unsigned xa2_underruns(void) { return s_underruns; }
uint64_t xa2_samples_played(void)
{
    uint64_t p;
    if (!s_audio_on) return 0;
    pthread_mutex_lock(&s_audio);
    audio_advance();
    p = s_pulled_total;
    pthread_mutex_unlock(&s_audio);
    return p;
}

/* ── GPU window, intro ──────────────────────────────────────────────────── */

unsigned long dah_gpu_flips;
void dah_gpu_sdl3_after_layout(void) {}

/* DAH_WASM_NODRAW=1: a back end that takes every batch and draws nothing, so the
 * pushbuffer, fences and flips run as before with no pixel or vertex-program work.
 * A measurement of what the CPU rasteriser costs, not a faithful mode: GET_REPORT's
 * occlusion counts come from the rasteriser and read 0 here. */
#include "nv2a_backend.h"
static void nd_draw(const Nv2aSurface *s, const Nv2aBatch *b) { (void)s; (void)b; }
static int nd_program(const Nv2aSurface *s, const Nv2aProgramBatch *b) { (void)s; (void)b; return 1; }
static void nd_flip(void) { dah_gpu_flips++; }
static const Nv2aBackend s_nodraw = { .draw = nd_draw, .draw_program = nd_program, .flip = nd_flip };

void dah_gpu_webgl_register(void);   /* src/dah_gpu_webgl.c */

void dah_gpu_sdl3_start(void)
{
    const char *e = getenv("DAH_WASM_NODRAW"), *g = getenv("DAH_WASM_WEBGL");
    if (g && *g == '1') {
        dah_gpu_webgl_register();       /* the browser: WebGL2 (issue 055) */
        return;
    }
    if (e && *e == '1') {
        nv2a_backend_register(&s_nodraw);
        fprintf(stderr, "[WASM] DAH_WASM_NODRAW: batches taken and not drawn (measurement)\n");
    }
}
int dah_gpu_sdl3_run_main(int (*guest_main)(void)) { return guest_main(); }
int dah_intro_run(void) { return 0; }

/* ── pads ───────────────────────────────────────────────────────────────── */

#include "xbox_winnt.h"
#include "xinput_xbox.h"
#ifndef ERROR_DEVICE_NOT_CONNECTED
#define ERROR_DEVICE_NOT_CONNECTED 0x48F
#endif
/* xinput_sdl3.c with no pad open: port 0 falls back to the keyboard. */
int xbox_InputKeyboardPoll(XBOX_INPUT_STATE *out);

/* The browser page's pad (tools/wasm/web_pre.js hands the page this block's address):
 *   +0 on       nonzero while the page drives port 0
 *   +4 packet   the page bumps it on every change, as XInput's dwPacketNumber
 *   +8 the XBOX_GAMEPAD the page fills from its keyboard or gamepad (18 bytes)
 * The page writes it in the shared memory; the game reads it when it polls. */
static volatile struct { uint32_t on, packet; XBOX_GAMEPAD pad; } s_web_pad;
uint32_t dah_web_pad_addr(void) { return (uint32_t)(uintptr_t)&s_web_pad; }

DWORD xbox_InputGetState(DWORD port, XBOX_INPUT_STATE *state)
{
    if (port >= 4 || !state) return ERROR_DEVICE_NOT_CONNECTED;
    if (port == 0 && s_web_pad.on) {
        state->dwPacketNumber = s_web_pad.packet;
        memcpy(&state->Gamepad, (const void *)&s_web_pad.pad, sizeof state->Gamepad);
        return 0;
    }
    if (port == 0 && xbox_InputKeyboardPoll(state)) return 0;
    return ERROR_DEVICE_NOT_CONNECTED;
}

/* ── host memory ────────────────────────────────────────────────────────── */

int sysinfo(struct sysinfo *si)
{
    memset(si, 0, sizeof *si);
    si->totalram = 0xFFFFFFFFul;
    si->freeram = 0xFFFFFFFFul;
    si->mem_unit = 1;
    return 0;
}
