/*
 * Where the game data and the saves are: command line, search order, the XBE
 * check, and disc images. See src/dah_paths.c and docs/release-builds-plan.md.
 */
#ifndef DAH_PATHS_H
#define DAH_PATHS_H

#include <stddef.h>

/* Resolves the game folder and the save folder. Returns 0 to run the game;
 * otherwise the process exit status (an error already reported, or --help). */
int dah_paths_resolve(int argc, char **argv);

const char *dah_paths_game_dir(void);   /* folder holding default.xbe, blocks/, movies/, or the disc image */
const char *dah_paths_xbe(void);        /* <game_dir>/default.xbe (a name only, for an image) */
const char *dah_paths_save_dir(void);   /* the emulated hard disk: saves, title data, caches */

/* Hands over the XBE that was checked (malloc'd; the caller frees it), read
 * from the folder or from the disc image. Returns 0 if there is none. */
int dah_paths_take_xbe(void **data, size_t *size);

#endif
