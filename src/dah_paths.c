/*
 * Where the game data and the saves are.
 *
 * The game: a disc image (.iso / .xiso), an extracted folder (default.xbe,
 * blocks/, movies/), or the path of default.xbe, standing for its folder.
 * Found in this order:
 *   1. --game-disc <path>  (or DAH_GAME_DISC), or --game-disc-fd <n>: a disc
 *      image as an open descriptor inherited from the parent. Android's file
 *      picker gives that and no path (android/README.md). Not remembered here:
 *      the app remembers its own grant and opens the image again each start.
 *   2. the path remembered in settings.ini from an earlier run
 *   3. beside the binary: a folder holding default.xbe (the binary's own, or
 *      game_files/ or game/ next to it), or exactly one .iso/.xiso there
 *   4. game_files/ in the working directory (the development layout)
 * The XBE must be the exact one the code was translated from: the recompiled
 * code is that executable's machine code, so another region or revision
 * cannot run. It is checked by SHA-1 before anything else happens.
 *
 * A disc image is read in place: the toolkit's file layer serves D:\ from it
 * (third_party/xboxrecomp/src/kernel/kernel_disc.c), and the image's path is
 * the game dir.
 *
 * Nothing found, and someone is there to ask (not a headless run): a message
 * box offers SDL's file and folder dialogs, until a game is chosen or the
 * player quits.
 *
 * The saves (the toolkit's emulated hard disk):
 *   1. --save-dir <path>  (or DAH_SAVE_DIR)
 *   2. portable mode: a file named portable.txt beside the binary puts saves
 *      and settings in that folder
 *   3. the per-user data folder, SDL_GetPrefPath(DAH_ORG, DAH_APP):
 *      ~/.local/share/..., ~/Library/Application Support/..., %APPDATA%\...
 * Saves made before this existed went to the toolkit's generic default
 * (~/.local/share/xboxrecomp); the title's own folders are copied over the
 * first time the new location is used, and the old copy is left alone.
 *
 * Plain C over SDL's file API, so it is the same on Linux, macOS and Windows.
 */
#include "dah_paths.h"
#include "kernel/kernel_disc.h"

#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DAH_ORG "SloppySeconds"
#define DAH_APP "DestroyAllHumans"

/* The executable the code in src/recomp/gen/ was translated from:
 * "Destroy All Humans!", title 0x54510026, NTSC (regions 0x3), version 1. */
#define DAH_XBE_SHA1     "0d560a63c543c7b484fc596fe56956b21b293189"
#define DAH_XBE_TITLE_ID 0x54510026u

#define PATH_LEN 4096

static char s_game_dir[PATH_LEN];
static char s_xbe[PATH_LEN];
static char s_save_dir[PATH_LEN];
static char s_data_dir[PATH_LEN];      /* settings.ini */
static void  *s_xbe_data;              /* the checked XBE, malloc'd */
static size_t s_xbe_size;

const char *dah_paths_game_dir(void) { return s_game_dir; }
const char *dah_paths_xbe(void)      { return s_xbe; }
const char *dah_paths_save_dir(void) { return s_save_dir; }

int dah_paths_take_xbe(void **data, size_t *size)
{
    if (!s_xbe_data)
        return 0;
    *data = s_xbe_data;
    *size = s_xbe_size;
    s_xbe_data = NULL;
    return 1;
}

static void keep_xbe(void *d, size_t n)
{
    free(s_xbe_data);
    s_xbe_data = d;
    s_xbe_size = n;
}

/* ── small helpers ─────────────────────────────────────────── */

static void report(const char *fmt, ...)
{
    char msg[2048];
    va_list ap;
    va_start(ap, fmt);
    SDL_vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    fprintf(stderr, "%s\n", msg);
    /* A player who double-clicked the game has no terminal: say it in a box
     * too, unless this is a headless or scripted run. */
    if (!getenv("RECOMP_HEADLESS") && !getenv("DAH_GPU_NOWIN"))
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Destroy All Humans!", msg, NULL);
}

static void join(char *out, const char *a, const char *b)
{
    size_t n = strlen(a);
    SDL_snprintf(out, PATH_LEN, "%s%s%s", a, (n && (a[n - 1] == '/' || a[n - 1] == '\\')) ? "" : "/", b);
}

static void strip_slash(char *p)
{
    size_t n = strlen(p);
    while (n > 1 && (p[n - 1] == '/' || p[n - 1] == '\\'))
        p[--n] = '\0';
}

static int path_type(const char *p)
{
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(p, &info))
        return SDL_PATHTYPE_NONE;
    return info.type;
}

static int is_dir(const char *p)  { return path_type(p) == SDL_PATHTYPE_DIRECTORY; }
static int is_file(const char *p) { return path_type(p) == SDL_PATHTYPE_FILE; }

static int ends_with_ci(const char *s, const char *suffix)
{
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && SDL_strcasecmp(s + n - m, suffix) == 0;
}

/* Absolute form of a path given on the command line or found relative to the
 * working directory: the toolkit stores the game and save folders as given,
 * and the guest's file I/O must not depend on where the process was started. */
static void absolute(char *out, const char *p)
{
#ifdef _WIN32
    if (!_fullpath(out, p, PATH_LEN))
        SDL_strlcpy(out, p, PATH_LEN);
#else
    char *r = realpath(p, NULL);
    if (r) {
        SDL_strlcpy(out, r, PATH_LEN);
        free(r);
    } else if (p[0] == '/') {
        SDL_strlcpy(out, p, PATH_LEN);
    } else {
        char *cwd = SDL_GetCurrentDirectory();
        join(out, cwd ? cwd : ".", p);
        SDL_free(cwd);
    }
#endif
    strip_slash(out);
}

/* ── SHA-1 (FIPS 180-1), for the XBE check ─────────────────── */

typedef struct { uint32_t h[5]; uint64_t len; uint8_t buf[64]; size_t n; } Sha1;

static uint32_t rol(uint32_t x, int k) { return (x << k) | (x >> (32 - k)); }

static void sha1_block(Sha1 *s, const uint8_t *p)
{
    uint32_t w[80], a, b, c, d, e, t;
    int i;
    for (i = 0; i < 16; i++)
        w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (; i < 80; i++)
        w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4];
    for (i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20)      { f = (b & c) | (~b & d);           k = 0x5A827999; }
        else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDC; }
        else             { f = b ^ c ^ d;                    k = 0xCA62C1D6; }
        t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e;
}

static void sha1_init(Sha1 *s)
{
    static const uint32_t h0[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    memcpy(s->h, h0, sizeof h0);
    s->len = 0;
    s->n = 0;
}

static void sha1_update(Sha1 *s, const void *data, size_t len)
{
    const uint8_t *p = data;
    s->len += len;
    while (len) {
        size_t k = 64 - s->n < len ? 64 - s->n : len;
        memcpy(s->buf + s->n, p, k);
        s->n += k; p += k; len -= k;
        if (s->n == 64) { sha1_block(s, s->buf); s->n = 0; }
    }
}

static void sha1_hex(Sha1 *s, char out[41])
{
    uint64_t bits = s->len * 8;
    uint8_t pad = 0x80, len8[8];
    int i;
    sha1_update(s, &pad, 1);
    pad = 0;
    while (s->n != 56)
        sha1_update(s, &pad, 1);
    for (i = 0; i < 8; i++)
        len8[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha1_update(s, len8, 8);
    for (i = 0; i < 5; i++)
        SDL_snprintf(out + 8 * i, 9, "%08x", s->h[i]);
}

/* ── the XBE check ─────────────────────────────────────────── */

/* Checks an XBE image already in memory. On a mismatch, explains what the
 * file is (title, region, version) so the player knows why it was refused.
 * DAH_ALLOW_ANY_XBE=1 skips the refusal, for development only. */
static int check_xbe(const uint8_t *d, size_t n, const char *where)
{
    Sha1 s;
    char hex[41];
    sha1_init(&s);
    sha1_update(&s, d, n);
    sha1_hex(&s, hex);
    if (strcmp(hex, DAH_XBE_SHA1) == 0)
        return 1;

    {
        uint32_t base = 0, cert = 0, title = 0, regions = 0, version = 0;
        char name[41] = "";
        if (n >= 0x200 && memcmp(d, "XBEH", 4) == 0) {
            memcpy(&base, d + 0x104, 4);
            memcpy(&cert, d + 0x118, 4);
            cert -= base;
            if (cert + 0xB0 <= n) {
                int i;
                memcpy(&title, d + cert + 0x08, 4);
                memcpy(&regions, d + cert + 0xA0, 4);
                memcpy(&version, d + cert + 0xAC, 4);
                for (i = 0; i < 40; i++)          /* UTF-16 title, ASCII part */
                    name[i] = (char)d[cert + 0x0C + 2 * i];
                name[40] = '\0';
            }
        }
        if (getenv("DAH_ALLOW_ANY_XBE")) {
            fprintf(stderr, "[PATHS] %s is not the supported XBE (sha1 %s); "
                            "running anyway (DAH_ALLOW_ANY_XBE)\n", where, hex);
            return 1;
        }
        if (title == DAH_XBE_TITLE_ID && regions == 0x3 && version == 1)
            report("%s is the right release of Destroy All Humans!, but the file differs from the "
                   "original (SHA-1 %s): it is modified or damaged. Dump the disc again.", where, hex);
        else if (title == DAH_XBE_TITLE_ID)
            report("%s is Destroy All Humans!, but not the version this build was made from "
                   "(regions 0x%X, version %u; this build needs the NTSC release, regions 0x3, version 1). "
                   "Other versions are different machine code and cannot run here.",
                   where, (unsigned)regions, (unsigned)version);
        else if (memcmp(d, "XBEH", 4) == 0)
            report("%s is not Destroy All Humans! (title \"%s\", id %08X).", where, name, (unsigned)title);
        else
            report("%s is not an Xbox executable.", where);
        return 0;
    }
}

/* Checks an XBE file and keeps its bytes for the loader (dah_paths_take_xbe),
 * so what runs is what was checked. */
static int check_xbe_file(const char *path)
{
    size_t n = 0;
    void *d = SDL_LoadFile(path, &n), *copy;
    if (!d) {
        report("Cannot read %s: %s", path, SDL_GetError());
        return 0;
    }
    if (!check_xbe(d, n, path) || !(copy = malloc(n ? n : 1))) {
        SDL_free(d);
        return 0;
    }
    memcpy(copy, d, n);
    SDL_free(d);
    keep_xbe(copy, n);
    return 1;
}

/* ── disc images ───────────────────────────────────────────── */

/* The path a disc given by descriptor is served under. Nothing is there. */
#define FD_DISC_NAME "/chosen-disc-image"

/* Mounts a disc image in the toolkit's file layer and checks its XBE. Nothing
 * is copied: the game reads its files out of the image. fd < 0: open `iso`. */
static int use_disc_image(const char *iso, int fd)
{
    char err[512];
    void *xbe;
    size_t n;

    if (!(fd < 0 ? xbox_disc_mount(iso, err, sizeof err)
                 : xbox_disc_mount_fd(fd, iso, err, sizeof err))) {
        report("%s: %s.", iso, err);
        return 0;
    }
    if (!xbox_disc_read_file("default.xbe", &xbe, &n)) {
        report("%s has no default.xbe: it is not a game disc, or the image is damaged.", iso);
        return 0;
    }
    if (!check_xbe(xbe, n, iso)) {
        free(xbe);
        return 0;
    }
    keep_xbe(xbe, n);
    return 1;
}

/* ── settings.ini: key=value lines ────────────────────────────
 * game_disc=<path> is written here; the graphics settings (src/dah_settings.c)
 * share the file. Setting one key keeps every other line as it was. */

int dah_paths_data_file(const char *name, char *out, size_t n)
{
    char p[PATH_LEN];
    if (!s_data_dir[0])
        return 0;
    join(p, s_data_dir, name);
    return SDL_strlcpy(out, p, n) < n;
}

static void settings_path(char *out) { join(out, s_data_dir, "settings.ini"); }

int dah_paths_setting_get(const char *key, char *out, size_t n)
{
    char p[PATH_LEN], *text, *line;
    size_t kl = strlen(key);
    int found = 0;
    if (!s_data_dir[0] || !n)
        return 0;
    settings_path(p);
    text = SDL_LoadFile(p, NULL);
    if (!text)
        return 0;
    for (line = text; line && *line; ) {
        char *next = strpbrk(line, "\r\n");
        if (next)
            *next++ = '\0';
        if (!strncmp(line, key, kl) && line[kl] == '=') {
            SDL_strlcpy(out, line + kl + 1, n);
            found = 1;          /* the last one wins */
        }
        line = next;
        while (line && (*line == '\r' || *line == '\n'))
            line++;
    }
    SDL_free(text);
    return found && out[0];
}

int dah_paths_setting_set(const char *key, const char *value)
{
    char p[PATH_LEN], *text, *line, *buf;
    size_t kl = strlen(key), len = 0, cap;
    SDL_IOStream *w;
    int ok = 0;
    if (!s_data_dir[0])
        return 0;
    settings_path(p);
    text = SDL_LoadFile(p, NULL);
    cap = (text ? strlen(text) : 0) + kl + strlen(value) + 4;
    buf = SDL_malloc(cap);
    if (!buf) {
        SDL_free(text);
        return 0;
    }
    for (line = text; line && *line; ) {
        char *next = strpbrk(line, "\r\n");
        if (next)
            *next++ = '\0';
        if (line[0] && !(!strncmp(line, key, kl) && line[kl] == '=')) {
            size_t l = strlen(line);
            memcpy(buf + len, line, l);
            len += l;
            buf[len++] = '\n';
        }
        line = next;
        while (line && (*line == '\r' || *line == '\n'))
            line++;
    }
    len += (size_t)SDL_snprintf(buf + len, cap - len, "%s=%s\n", key, value);
    w = SDL_IOFromFile(p, "wb");
    if (w) {
        ok = SDL_WriteIO(w, buf, len) == len;
        ok = SDL_CloseIO(w) && ok;
    }
    SDL_free(buf);
    SDL_free(text);
    return ok;
}

static int settings_get_disc(char *out) { return dah_paths_setting_get("game_disc", out, PATH_LEN); }
static void settings_set_disc(const char *disc) { dah_paths_setting_set("game_disc", disc); }

/* ── resolving the game ────────────────────────────────────── */

/* A candidate given as a path: folder, XBE, or image. Sets s_game_dir.
 * Returns 1 found, 0 not a game, -1 a game that was refused (reported). */
static int try_game(const char *given)
{
    char p[PATH_LEN], xbe[PATH_LEN];
    absolute(p, given);
    if (is_dir(p)) {
        join(xbe, p, "default.xbe");
        if (!is_file(xbe))
            return 0;
        if (!check_xbe_file(xbe))
            return -1;
        SDL_strlcpy(s_game_dir, p, PATH_LEN);
        return 1;
    }
    if (!is_file(p))
        return 0;
    if (ends_with_ci(p, ".xbe")) {
        char *slash = strrchr(p, '/');
#ifdef _WIN32
        char *bs = strrchr(p, '\\');
        if (bs > slash) slash = bs;
#endif
        if (!check_xbe_file(p))
            return -1;
        if (slash)
            *slash = '\0';
        SDL_strlcpy(s_game_dir, p, PATH_LEN);
        return 1;
    }
    if (!use_disc_image(p, -1))
        return -1;
    SDL_strlcpy(s_game_dir, p, PATH_LEN);   /* the image is the game dir */
    return 1;
}

/* Exactly one disc image in `dir`, or none. */
typedef struct { const char *dir; char found[PATH_LEN]; int count; } IsoSearch;

static SDL_EnumerationResult SDLCALL find_iso(void *ud, const char *dirname, const char *fname)
{
    IsoSearch *s = ud;
    (void)dirname;
    if (ends_with_ci(fname, ".iso") || ends_with_ci(fname, ".xiso")) {
        if (s->count++ == 0)
            join(s->found, s->dir, fname);
    }
    return SDL_ENUM_CONTINUE;
}

static int resolve_game(const char *arg, const char *bin_dir, char *searched, size_t searched_len)
{
    char p[PATH_LEN];
    int r;

#define SEARCHED(...) do { size_t _n = strlen(searched); \
        SDL_snprintf(searched + _n, searched_len - _n, __VA_ARGS__); } while (0)

    if (arg) {
        r = try_game(arg);
        if (r == 0)
            report("--game-disc %s: not a disc image, an XBE, or a folder holding default.xbe.", arg);
        if (r == 1) {
            absolute(p, arg);
            settings_set_disc(p);
        }
        return r == 1;
    }
    if (settings_get_disc(p)) {
        r = try_game(p);
        if (r != 0)
            return r == 1;
        SEARCHED("  %s (remembered from the last run; no longer there)\n", p);
    }
    if (bin_dir) {
        static const char *sub[] = { "", "game_files", "game" };
        size_t i;
        IsoSearch s;
        for (i = 0; i < SDL_arraysize(sub); i++) {
            join(p, bin_dir, sub[i]);
            r = try_game(p);
            if (r != 0) {
                if (r == 1)
                    settings_set_disc(s_game_dir);
                return r == 1;
            }
        }
        memset(&s, 0, sizeof s);
        s.dir = bin_dir;
        SDL_EnumerateDirectory(bin_dir, find_iso, &s);
        if (s.count == 1) {
            r = try_game(s.found);
            if (r == 1)
                settings_set_disc(s.found);
            return r == 1;
        }
        SEARCHED("  %s (a folder with default.xbe, game_files/ or game/ in it, or one .iso%s)\n",
                 bin_dir, s.count > 1 ? "; found several .iso files, pass one with --game-disc" : "");
    }
    r = try_game("game_files");
    if (r != 0)
        return r == 1;
    SEARCHED("  game_files/ in the working directory\n");
    return 0;
#undef SEARCHED
}

/* ── resolving the saves ───────────────────────────────────── */

#ifndef _WIN32
/* Copies one folder tree (the title's save folders) with plain stdio. */
static int copy_tree(const char *from, const char *to);

typedef struct { const char *from, *to; int ok; } CopyCtx;

static SDL_EnumerationResult SDLCALL copy_one(void *ud, const char *dirname, const char *fname)
{
    CopyCtx *c = ud;
    char src[PATH_LEN], dst[PATH_LEN];
    (void)dirname;
    join(src, c->from, fname);
    join(dst, c->to, fname);
    if (is_dir(src)) {
        if (!copy_tree(src, dst))
            c->ok = 0;
    } else {
        size_t n = 0;
        void *d = SDL_LoadFile(src, &n);
        if (!d || !SDL_SaveFile(dst, d, n))
            c->ok = 0;
        SDL_free(d);
    }
    return c->ok ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}

static int copy_tree(const char *from, const char *to)
{
    CopyCtx c = { from, to, 1 };
    if (!SDL_CreateDirectory(to))
        return 0;
    SDL_EnumerateDirectory(from, copy_one, &c);
    return c.ok;
}

/* Saves from before this file existed went to the toolkit's generic folder.
 * Copy this title's folders the first time the new location is used. */
static void migrate_old_saves(void)
{
    static const char *dirs[] = { "UDATA/54510026", "TDATA/54510026" };
    char old_base[PATH_LEN], probe[PATH_LEN];
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    size_t i;

    if (xdg && xdg[0])
        join(old_base, xdg, "xboxrecomp");
    else if (home)
        SDL_snprintf(old_base, sizeof old_base, "%s/.local/share/xboxrecomp", home);
    else
        return;
    join(probe, s_save_dir, "UDATA/54510026");
    if (is_dir(probe))
        return;                               /* already has this title's saves */
    for (i = 0; i < SDL_arraysize(dirs); i++) {
        char from[PATH_LEN], to[PATH_LEN];
        join(from, old_base, dirs[i]);
        join(to, s_save_dir, dirs[i]);
        if (is_dir(from)) {
            int ok = copy_tree(from, to);
            fprintf(stderr, "[PATHS] %s saves from %s to %s\n",
                    ok ? "copied" : "FAILED to copy", from, to);
        }
    }
}
#endif

/* ── asking the player ─────────────────────────────────────── */

/* SDL's file dialogs answer through a callback, possibly on another thread,
 * and need the main thread's event loop running meanwhile (the portal dialog
 * talks over D-Bus). This runs on the main thread before the game starts,
 * as the intro does, so nothing else is using SDL yet. */
typedef struct { SDL_AtomicInt done; char path[PATH_LEN]; char error[512]; } Pick;

static void SDLCALL on_pick(void *ud, const char *const *files, int filter)
{
    Pick *pk = ud;
    (void)filter;
    if (!files)
        SDL_strlcpy(pk->error, SDL_GetError(), sizeof pk->error);
    else if (files[0])
        SDL_strlcpy(pk->path, files[0], sizeof pk->path);
    SDL_SetAtomicInt(&pk->done, 1);
}

/* Shows the open-file (folder = 0) or open-folder dialog and waits for it.
 * Returns 1 with a path, 0 cancelled, -1 no dialog available. */
static int pick(int folder, char *out)
{
    static const SDL_DialogFileFilter filters[] = {
        { "Xbox disc image or default.xbe", "iso;xiso;xbe" },
        { "All files", "*" },
    };
    Pick pk;
    memset(&pk, 0, sizeof pk);
    if (folder)
        SDL_ShowOpenFolderDialog(on_pick, &pk, NULL, NULL, false);
    else
        SDL_ShowOpenFileDialog(on_pick, &pk, NULL, filters, (int)SDL_arraysize(filters), NULL, false);
    while (!SDL_GetAtomicInt(&pk.done))
        SDL_WaitEventTimeout(NULL, 50);
    if (pk.path[0]) {
        SDL_strlcpy(out, pk.path, PATH_LEN);
        return 1;
    }
    if (pk.error[0]) {
        fprintf(stderr, "[PATHS] no file dialog: %s\n", pk.error);
        return -1;
    }
    return 0;
}

/* Nothing was found: ask, until a game is chosen or the player quits.
 * Returns 1 found (s_game_dir set and remembered), 0 quit, -1 cannot ask. */
static int ask_for_game(const char *searched)
{
    enum { QUIT, IMAGE, FOLDER };
    static const SDL_MessageBoxButtonData buttons[] = {
        { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, QUIT, "Quit" },
        { 0, FOLDER, "Choose folder..." },
        { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, IMAGE, "Choose disc image..." },
    };
    char msg[4096 + 512];
    int asked = 0;

    if (getenv("RECOMP_HEADLESS") || getenv("DAH_GPU_NOWIN"))
        return -1;
    SDL_snprintf(msg, sizeof msg,
                 "This needs your own copy of Destroy All Humans! for the Xbox (NTSC).\n\n"
                 "Choose your disc image (.iso), or the folder holding the extracted "
                 "disc (default.xbe, blocks, movies). It is remembered for next time.%s%s",
                 searched[0] ? "\n\nLooked in:\n" : "", searched);
    if (!SDL_Init(SDL_INIT_VIDEO))
        return -1;
    for (;;) {
        SDL_MessageBoxData box = {
            SDL_MESSAGEBOX_INFORMATION, NULL, "Destroy All Humans!",
            asked ? "That was not the game. Choose your disc image (.iso), or the folder "
                    "holding the extracted disc (default.xbe, blocks, movies)."
                  : msg,
            (int)SDL_arraysize(buttons), buttons, NULL
        };
        char path[PATH_LEN];
        int choice = QUIT, r;

        if (!SDL_ShowMessageBox(&box, &choice)) {
            fprintf(stderr, "[PATHS] no message box: %s\n", SDL_GetError());
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            return -1;
        }
        if (choice != IMAGE && choice != FOLDER) {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            return 0;
        }
        r = pick(choice == FOLDER, path);
        if (r < 0) {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            return -1;
        }
        if (r == 0)
            continue;                             /* cancelled: ask again */
        asked = 1;
        r = try_game(path);
        if (r == 0)
            report("%s is not a disc image, an XBE, or a folder holding default.xbe.", path);
        if (r == 1) {
            char abs_path[PATH_LEN];
            absolute(abs_path, path);
            settings_set_disc(abs_path);
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            return 1;
        }
    }
}

/* ── entry point ───────────────────────────────────────────── */

static void usage(const char *argv0)
{
    printf("usage: %s [--game-disc <path>] [--save-dir <path>]\n"
           "\n"
           "  --game-disc <path>  the game: an Xbox disc image (.iso/.xiso), the\n"
           "                      extracted disc folder, or its default.xbe.\n"
           "                      Remembered for later runs. Default: what was\n"
           "                      remembered, then the folder of this program, then\n"
           "                      game_files/ in the working directory.\n"
           "  --game-disc-fd <n>  a disc image as an open file descriptor.\n"
           "  --save-dir <path>   where saves go. Default: the per-user data folder,\n"
           "                      or beside this program when portable.txt is there.\n"
           "\n"
           "Only the NTSC release of Destroy All Humans! (2005) is supported.\n",
           argv0);
}

int dah_paths_resolve(int argc, char **argv)
{
    const char *game_arg = getenv("DAH_GAME_DISC");
    const char *save_arg = getenv("DAH_SAVE_DIR");
    const char *fd_arg = NULL;
    const char *bin = SDL_GetBasePath();       /* owned by SDL */
    char bin_dir[PATH_LEN] = "", portable[PATH_LEN], searched[4096] = "";
    int i;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            usage(argv[0]);
            return 2;
        } else if (!strcmp(argv[i], "--game-disc") && i + 1 < argc) {
            game_arg = argv[++i];
        } else if (!strncmp(argv[i], "--game-disc=", 12)) {
            game_arg = argv[i] + 12;
        } else if (!strcmp(argv[i], "--game-disc-fd") && i + 1 < argc) {
            fd_arg = argv[++i];
        } else if (!strcmp(argv[i], "--save-dir") && i + 1 < argc) {
            save_arg = argv[++i];
        } else if (!strncmp(argv[i], "--save-dir=", 11)) {
            save_arg = argv[i] + 11;
        } else {
            fprintf(stderr, "unknown argument: %s\n", argv[i]);
            usage(argv[0]);
            return 1;
        }
    }

    if (bin) {
        SDL_strlcpy(bin_dir, bin, sizeof bin_dir);
        strip_slash(bin_dir);
    }

    /* Data folder (settings.ini, the extracted disc) and the default saves. */
    join(portable, bin_dir, "portable.txt");
    if (bin_dir[0] && is_file(portable)) {
        SDL_strlcpy(s_data_dir, bin_dir, sizeof s_data_dir);
        join(s_save_dir, bin_dir, "saves");
        fprintf(stderr, "[PATHS] portable mode (%s)\n", portable);
    } else {
        char *pref = SDL_GetPrefPath(DAH_ORG, DAH_APP);
        if (!pref) {
            report("Cannot find or create the per-user data folder: %s", SDL_GetError());
            return 1;
        }
        SDL_strlcpy(s_data_dir, pref, sizeof s_data_dir);
        strip_slash(s_data_dir);
        SDL_free(pref);
        join(s_save_dir, s_data_dir, "saves");
    }
    if (save_arg)
        absolute(s_save_dir, save_arg);
    if (!SDL_CreateDirectory(s_save_dir)) {
        report("Cannot create the save folder %s: %s", s_save_dir, SDL_GetError());
        return 1;
    }

    if (fd_arg) {
        char *end;
        long fd = strtol(fd_arg, &end, 10);
        if (*end || end == fd_arg || fd < 0 || fd > INT32_MAX) {
            report("--game-disc-fd %s: not a file descriptor.", fd_arg);
            return 1;
        }
        if (!use_disc_image(FD_DISC_NAME, (int)fd))
            return 1;                          /* reported there */
        SDL_strlcpy(s_game_dir, FD_DISC_NAME, sizeof s_game_dir);
    } else if (!resolve_game(game_arg, bin_dir[0] ? bin_dir : NULL, searched, sizeof searched)) {
        int asked;
        if (game_arg)
            return 1;                          /* reported by try_game */
        asked = ask_for_game(searched);
        if (asked == 0)
            return 1;                          /* the player chose Quit */
        if (asked < 0) {
            report("Could not find the game. Looked in:\n%s\n"
                   "Put your disc image (.iso) or the extracted disc folder beside this program, "
                   "or run it with --game-disc <path>.", searched);
            return 1;
        }
    }
    join(s_xbe, s_game_dir, "default.xbe");

#ifndef _WIN32
    if (!save_arg)                             /* an explicit folder is left as given */
        migrate_old_saves();
#endif
    fprintf(stderr, "[PATHS] game %s\n[PATHS] saves %s\n", s_game_dir, s_save_dir);
    return 0;
}
