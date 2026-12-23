/* src/dah_paths.c for the headless wasm build (tools/wasm_boot_build.sh, issue 052).
 *
 * The native file finds the game and the save folder through SDL3 (dialogs, the
 * per-user folder, portable mode). A headless run in node has none of that, so the
 * same answers come from the variables the native file also honours first:
 *   DAH_GAME_DISC  the extracted disc folder (default.xbe, blocks/, movies/ ...)
 *   DAH_SAVE_DIR   the emulated hard disk (a scratch copy: never the user's saves)
 * Both are required. Settings (settings.ini) are not read: get answers "not set",
 * so every graphics switch keeps its default, and set reports not saved. */
#include "dah_paths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define PATH_LEN 1024
static char s_game_dir[PATH_LEN], s_xbe[PATH_LEN], s_save_dir[PATH_LEN];

const char *dah_paths_game_dir(void) { return s_game_dir; }
const char *dah_paths_xbe(void)      { return s_xbe; }
const char *dah_paths_save_dir(void) { return s_save_dir; }

int dah_paths_resolve(int argc, char **argv)
{
    const char *game = getenv("DAH_GAME_DISC"), *save = getenv("DAH_SAVE_DIR");
    struct stat st;

    (void)argc; (void)argv;
    if (!game || !save) {
        fprintf(stderr, "[PATHS] wasm: set DAH_GAME_DISC (the disc folder) and"
                        " DAH_SAVE_DIR (a scratch save folder)\n");
        return 1;
    }
    snprintf(s_game_dir, sizeof s_game_dir, "%s", game);
    snprintf(s_save_dir, sizeof s_save_dir, "%s", save);
    snprintf(s_xbe, sizeof s_xbe, "%s/default.xbe", s_game_dir);
    if (stat(s_xbe, &st) != 0) {
        fprintf(stderr, "[PATHS] wasm: no %s\n", s_xbe);
        return 1;
    }
    mkdir(s_save_dir, 0755);
    fprintf(stderr, "[PATHS] game %s\n[PATHS] saves %s\n", s_game_dir, s_save_dir);
    return 0;
}

int dah_paths_take_xbe(void **data, size_t *size)
{
    FILE *f = fopen(s_xbe, "rb");
    long n;
    void *d;

    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    d = malloc((size_t)n);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) {
        free(d);
        fclose(f);
        return 0;
    }
    fclose(f);
    *data = d;
    *size = (size_t)n;
    return 1;
}

int dah_paths_setting_get(const char *key, char *out, size_t n)
{ (void)key; (void)out; (void)n; return 0; }
int dah_paths_setting_set(const char *key, const char *value)
{ (void)key; (void)value; return 0; }
