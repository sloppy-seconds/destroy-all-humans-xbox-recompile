/*
 * Graphics settings and the F1 menu.
 *
 * The settings are the graphics switches of docs/graphics-improvement-plan.md
 * (environment variables read by dah_gpu_draw.c, the toolkit and the readable
 * detail-level code). This file gives them a home in settings.ini and a menu:
 *
 * At start-up (dah_settings_startup, from main() after the paths are known),
 * for an interactive run on the GPU path, each variable that is NOT already
 * set in the environment is set from settings.ini, or else from the default
 * below. So a variable given on the command line still wins, and everything
 * downstream keeps reading the environment as before.
 *
 * Interactive means: DAH_GPU_SDL3 and DAH_GPU_DRAW on, and neither
 * RECOMP_HEADLESS nor DAH_GPU_NOWIN set. Scripted and headless runs (every
 * verification script sets one of those) therefore keep the console's output
 * and are never changed by what a player chose. DAH_ENHANCE=0 does the same
 * for an interactive run (tools/play.sh ENHANCE=0).
 *
 * The menu (F1 in the window) changes a setting and saves it at once. Filtering,
 * post-processing and the detail distance apply on the next frame; internal
 * resolution, MSAA and widescreen are fixed when the game starts, and the menu
 * says so next to a changed value.
 */
#include "dah_paths.h"
#include "dah_compat.h"
#include "dah_font8x8.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* dah_gpu_draw.c */
void dah_gpu_draw_set_filtering(int aniso, int trilinear);
void dah_gpu_draw_set_post(int fxaa, float cas);
void dah_gpu_draw_overlay(const uint32_t *rgba, int w, int h);
/* src/readable/small.c */
extern float dah_lod_bias;

enum { APPLY_NOW, APPLY_RESTART };

typedef struct {
    const char *key;        /* settings.ini */
    const char *env;        /* the variable it feeds */
    const char *label;
    int apply;
    int nopt;
    const char *val[6];     /* as written to the environment and the file */
    const char *show[6];    /* as shown in the menu */
    int dflt;               /* option index */
} Setting;

static const Setting k_set[] = {
    { "resolution", "DAH_GPU_RES_SCALE", "Internal resolution", APPLY_RESTART, 4,
      { "1", "2", "3", "4" },
      { "1x  640x480", "2x  1280x960", "3x  1920x1440", "4x  2560x1920" }, 1 },
    { "msaa", "DAH_GPU_MSAA", "Anti-aliasing (MSAA)", APPLY_RESTART, 4,
      { "1", "2", "4", "8" }, { "off", "2x", "4x", "8x" }, 2 },
    { "anisotropic", "DAH_GPU_ANISO", "Anisotropic filtering", APPLY_NOW, 5,
      { "0", "2", "4", "8", "16" }, { "off", "2x", "4x", "8x", "16x" }, 4 },
    { "trilinear", "DAH_GPU_TRILINEAR", "Trilinear mipmaps", APPLY_NOW, 2,
      { "0", "1" }, { "off", "on" }, 1 },
    { "fxaa", "DAH_GPU_FXAA", "FXAA edge smoothing", APPLY_NOW, 2,
      { "0", "1" }, { "off", "on" }, 0 },
    { "sharpening", "DAH_GPU_CAS", "Sharpening", APPLY_NOW, 6,
      { "0", "0.2", "0.4", "0.6", "0.8", "1" },
      { "off", "0.2", "0.4", "0.6", "0.8", "1.0" }, 2 },
    { "detail", "DAH_LOD_BIAS", "Detail distance", APPLY_NOW, 3,
      { "1", "1.5", "2" }, { "normal", "1.5x", "2x  (thins the beam)" }, 0 },
    { "widescreen", "RECOMP_VIDEO_WIDESCREEN", "Widescreen 16:9", APPLY_RESTART, 2,
      { "0", "1" }, { "off", "on" }, 1 },
};
#define N_SET ((int)(sizeof k_set / sizeof k_set[0]))

/* A headset or a phone starts lower (option values; a saved or given one still wins). Its GPU has
 * a small part of a PC's speed, and in VR draws everything twice: 4x and MSAA 4, which the
 * display's height would choose, took 90 ms a frame on a Quest 2, 2x and MSAA 2 under 20. */
static const struct { const char *key, *val; } k_mobile[] = {
    { "resolution", "2" }, { "msaa", "2" }, { "anisotropic", "4" }, { "sharpening", "0" },
};

static int s_active;            /* startup applied: the menu is available */
static int s_cur[N_SET];        /* chosen option */
static int s_boot[N_SET];       /* option in force since start-up */
static int s_open, s_row;
static int s_saved_ok = 1;

static int env_on(const char *name)
{
    const char *e = getenv(name);
    return e && e[0] && e[0] != '0';
}

/* The option index for a value string; -1 if it is none of them. Numeric
 * compare, so "4" and "4.0" match. */
static int option_of(const Setting *s, const char *v)
{
    int i;
    for (i = 0; i < s->nopt; i++)
        if (!strcmp(s->val[i], v) || atof(s->val[i]) == atof(v))
            return i;
    return -1;
}

/* Which settings came from the built-in default, not settings.ini or the
 * environment: those the display may still choose (dah_settings_display). */
static int s_from_default[sizeof k_set / sizeof k_set[0]];

void dah_settings_startup(void)
{
    int i;
    if (!env_on("DAH_GPU_SDL3") || !env_on("DAH_GPU_DRAW") ||
        getenv("RECOMP_HEADLESS") || getenv("DAH_GPU_NOWIN"))
        return;
    if (getenv("DAH_ENHANCE") && !env_on("DAH_ENHANCE"))
        return;
    for (i = 0; i < N_SET; i++) {
        const Setting *s = &k_set[i];
        const char *e = getenv(s->env);
        char v[64];
        int k = -1;
        if (e && e[0]) {
            k = option_of(s, e);            /* the command line wins */
        } else {
            if (dah_paths_setting_get(s->key, v, sizeof v))
                k = option_of(s, v);
            if (k < 0) {
                k = s->dflt;
                s_from_default[i] = 1;
#ifdef __ANDROID__
                for (size_t m = 0; m < sizeof k_mobile / sizeof k_mobile[0]; m++)
                    if (!strcmp(k_mobile[m].key, s->key)) {
                        k = option_of(s, k_mobile[m].val);
                        s_from_default[i] = 0;      /* not the display's to choose */
                    }
#endif
            }
            setenv(s->env, s->val[k], 1);
        }
        s_cur[i] = s_boot[i] = k < 0 ? s->dflt : k;
    }
    s_active = 1;
    fprintf(stderr, "[SETTINGS] graphics from settings.ini and defaults; F1 in the window for the menu\n");
}

/* The display's height in pixels, once SDL video is up (src/dah_gpu_sdl3.c,
 * before the draw path reads DAH_GPU_RES_SCALE). If the player never chose an
 * internal resolution, take the largest scale whose 480-line frame still fits
 * the screen: 2x on 1080p, 3x on 1440p, 4x on 4K. Never below the old default
 * of 2x, where a small screen still gets supersampling. Not saved: it follows
 * the monitor until the player picks one in the menu. */
void dah_settings_display(int height)
{
    int i = -1, n, k;
    for (n = 0; n < N_SET; n++)
        if (!strcmp(k_set[n].key, "resolution"))
            i = n;
    if (!s_active || i < 0 || !s_from_default[i] || height <= 0)
        return;
    k = height / 480;               /* option index k is scale k+1 */
    k = k < 2 ? 2 : k > 4 ? 4 : k;
    k -= 1;
    setenv(k_set[i].env, k_set[i].val[k], 1);
    s_cur[i] = s_boot[i] = k;
    fprintf(stderr, "[SETTINGS] display is %d pixels high: internal resolution %s\n",
            height, k_set[i].show[k]);
}

/* ── live application ───────────────────────────────────────── */

static int idx(const char *key)
{
    int i;
    for (i = 0; i < N_SET; i++)
        if (!strcmp(k_set[i].key, key))
            return i;
    return 0;
}

static float cur_f(const char *key)
{
    int i = idx(key);
    return (float)atof(k_set[i].val[s_cur[i]]);
}

/* Only the group the setting belongs to: a filtering change empties the
 * sampler cache, which nothing else should cause. */
static void apply_live(const char *key)
{
    if (!strcmp(key, "anisotropic") || !strcmp(key, "trilinear"))
        dah_gpu_draw_set_filtering((int)cur_f("anisotropic"), (int)cur_f("trilinear"));
    else if (!strcmp(key, "fxaa") || !strcmp(key, "sharpening"))
        dah_gpu_draw_set_post((int)cur_f("fxaa"), cur_f("sharpening"));
    else if (!strcmp(key, "detail"))
        dah_lod_bias = cur_f("detail");
}

/* ── drawing ────────────────────────────────────────────────── */

#define COLS 60
#define LINE 12                         /* pixels per text line */
#define PAD  12
#define MW   (COLS * 8 + 2 * PAD)
#define MH   ((N_SET + 6) * LINE + 2 * PAD)

static uint32_t s_px[MW * MH];

/* RGBA8 in memory order (R8G8B8A8_UNORM): little-endian 0xAABBGGRR. */
#define RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)

static void fill(int x, int y, int w, int h, uint32_t c)
{
    int i, j;
    for (j = y; j < y + h && j < MH; j++)
        for (i = x; i < x + w && i < MW; i++)
            s_px[j * MW + i] = c;
}

static void text(int x, int y, const char *t, uint32_t c)
{
    for (; *t && x + 8 <= MW; t++, x += 8) {
        unsigned ch = (unsigned char)*t;
        int r, b;
        if (ch < 32 || ch > 126)
            ch = '?';
        for (r = 0; r < 8; r++)
            for (b = 0; b < 8; b++)
                if (dah_font8x8[ch - 32][r] >> b & 1)
                    s_px[(y + r) * MW + x + b] = c;
    }
}

static void redraw(void)
{
    const uint32_t bg = RGBA(12, 14, 20, 225), hi = RGBA(48, 64, 104, 235);
    const uint32_t white = RGBA(240, 240, 240, 255), dim = RGBA(150, 156, 168, 255);
    const uint32_t accent = RGBA(132, 214, 120, 255), warn = RGBA(240, 196, 96, 255);
    int i, y = PAD, need_restart = 0;
    char buf[96];

    if (!s_open) {
        dah_gpu_draw_overlay(NULL, 0, 0);
        return;
    }
    fill(0, 0, MW, MH, bg);
    fill(0, 0, MW, 1, accent);
    text(PAD, y, "GRAPHICS", accent);
    text(MW - PAD - 8 * 11, y, "F1 to close", dim);
    y += 2 * LINE;
    for (i = 0; i < N_SET; i++) {
        const Setting *s = &k_set[i];
        int pending = s->apply == APPLY_RESTART && s_cur[i] != s_boot[i];
        if (i == s_row)
            fill(PAD - 4, y - 2, MW - 2 * PAD + 8, LINE, hi);
        text(PAD, y, s->label, i == s_row ? white : dim);
        snprintf(buf, sizeof buf, "%s %s %s",
                 s_cur[i] > 0 ? "<" : " ", s->show[s_cur[i]], s_cur[i] < s->nopt - 1 ? ">" : "");
        text(PAD + 8 * 24, y, buf, white);
        if (pending) {
            text(MW - PAD - 8 * 9, y, "restart", warn);
            need_restart = 1;
        }
        y += LINE;
    }
    y += LINE;
    text(PAD, y, "Up/Down choose   Left/Right change   D defaults", dim);
    y += LINE;
    if (!s_saved_ok)
        text(PAD, y, "Could not write settings.ini", warn);
    else if (need_restart)
        text(PAD, y, "Saved. Marked settings take effect next start.", warn);
    else
        text(PAD, y, "Saved. Changes apply now.", dim);
    dah_gpu_draw_overlay(s_px, MW, MH);
}

/* ── input (window thread) ──────────────────────────────────── */

enum { MK_F1 = 1, MK_UP, MK_DOWN, MK_LEFT, MK_RIGHT, MK_ESC, MK_D };

int dah_settings_available(void) { return s_active; }
int dah_settings_menu_open(void) { return s_open; }

static void changed(int i)
{
    s_saved_ok = dah_paths_setting_set(k_set[i].key, k_set[i].val[s_cur[i]]);
    if (k_set[i].apply == APPLY_NOW)
        apply_live(k_set[i].key);
}

/* A key press for the menu (repeats included). Returns 1 if the menu took it:
 * while the menu is open it takes every key. */
int dah_settings_key(int mk)
{
    int i;
    if (!s_active)
        return 0;
    if (!s_open) {
        if (mk != MK_F1)
            return 0;
        s_open = 1;
        redraw();
        return 1;
    }
    switch (mk) {
    case MK_F1: case MK_ESC: s_open = 0; break;
    case MK_UP:    s_row = (s_row + N_SET - 1) % N_SET; break;
    case MK_DOWN:  s_row = (s_row + 1) % N_SET; break;
    case MK_LEFT:  if (s_cur[s_row] > 0) { s_cur[s_row]--; changed(s_row); } break;
    case MK_RIGHT: if (s_cur[s_row] < k_set[s_row].nopt - 1) { s_cur[s_row]++; changed(s_row); } break;
    case MK_D:
        for (i = 0; i < N_SET; i++)
            if (s_cur[i] != k_set[i].dflt) {
                s_cur[i] = k_set[i].dflt;
                changed(i);
            }
        break;
    default: break;
    }
    redraw();
    return 1;
}
