/*
 * Full-screen movies: the `movie` bindings the scripts use to play the intro
 * (FullScreen, IsPlaying, Stop) and the routines behind them. Mirrored in
 * TypeScript by web/headless/src/systems/movies.ts.
 *
 * The player state is two globals: a mode (0x2867F8) choosing between two
 * players, and flags (0x2867F4). FullScreen sets the mode to 2. Player 1 is
 * playing while it has a handle (0x286878); player 2 while its channel index
 * (int16 at 0x2591AC) is not negative.
 *
 * FullScreen and Stop open and close the real player, so the shadow harness
 * would do that twice: their writes functions decline (-1, the original runs
 * alone), and they are checked with DAH_READABLE=on and the game's Lua trace.
 */
#include "readable.h"

#include <stdbool.h>

#define MOVIE_FLAGS_VA     0x002867F4u   /* bit 0: started; bit 1: cleared by Stop */
#define MOVIE_MODE_VA      0x002867F8u   /* 1 or 2: which player */
#define MOVIE_P1_HANDLE_VA 0x00286878u
#define MOVIE_P2_CHANNEL_VA 0x002591ACu  /* int16, -1 when idle */
#define MOVIE_P1_AUX_VA    0x00286800u
#define MOVIE_P1_AUX_OBJ_VA 0x002867FCu

#define P2_OPEN_VA     0x00123180u   /* open a file in player 2; al = it worked */
#define P1_STOP_VA     0x001232A0u
#define P1_AUX_STOP_VA 0x000CFCE0u   /* thiscall on 0x2867FC */
#define P2_STOP_VA     0x00122CA0u
#define LUA_ARG_STRING_VA 0x00139520u /* thiscall (script state), index: the string */
#define MOVIE_PATH_VA  0x000DA9A0u   /* fastcall (name, out[0x104]): prefix the disc's root unless there is a ':' */
#define LUA_PUSH_BOOL_VA 0x001390D0u /* thiscall (script state), bool: 1 or nil */

#define MOVIE_MODE (GUEST_U32(MOVIE_MODE_VA))
#define MOVIE_FLAGS (*GUEST(uint8_t, MOVIE_FLAGS_VA))

/* 0x001226A0 (0x00123380 for player 1, 0x00122CF0 for player 2) */
static bool movie_is_playing(void)
{
    if (MOVIE_MODE == 1)
        return GUEST_U32(MOVIE_P1_HANDLE_VA) != 0;
    return *GUEST(const int16_t, MOVIE_P2_CHANNEL_VA) >= 0;
}

void movie_glue_is_playing(void) { g_eax = movie_is_playing() ? 1u : 0u; guest_return(0); }

int movie_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }
int movie_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* Lua 4.0 pushes write one 8-byte stack slot at L->top (+0) and move it on. */
int movie_writes_lua_push(GuestRange *out, int max)
{
    uint32_t top = GUEST_U32(g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, 4);
    return add_write_range(out, max, n, top, 8);
}

/* 0x00122760: draw the frame of player 2's film, when that player is in use and playing. */
#define P2_IS_PLAYING_VA 0x00122CF0u         /* () -> al */
#define P2_DRAW_VA       0x00122E50u         /* () */
enum { MOVIE_PLAYER_2 = 2 };

static void movie_draw(void)
{
    if (MOVIE_MODE == MOVIE_PLAYER_2 && (guest_call(P2_IS_PLAYING_VA, 0, 0, 0, NULL) & 0xFFu))
        guest_call(P2_DRAW_VA, 0, 0, 0, NULL);
}

/* No arguments; plain ret; the draw is a tail jump; its one caller reads no result. */
void movie_glue_draw(void)
{
    movie_draw();
    guest_return(0);
}

/* 0x00122910 movie.IsPlaying(): one result, true or nil. */
void movie_glue_lua_is_playing(void)
{
    uint32_t entry = g_esp;
    uint32_t L = g_ecx;
    uint32_t yes = movie_is_playing() ? 1u : 0u;
    g_esp = entry - 4u;                       /* esi saved */
    guest_call(LUA_PUSH_BOOL_VA, L, g_edx, 1, &yes);
    g_esp = entry;
    g_eax = 1;                                /* results */
    guest_return(0);
}

/* 0x00122780: play a file full screen. A movie already playing counts as
 * success; otherwise player 2 opens it. Either way on success: started,
 * and the mode is player 2. */
static bool movie_full_screen(uint32_t path, uint32_t entry_edx)
{
    if (!movie_is_playing() && !(guest_call(P2_OPEN_VA, path, entry_edx, 0, NULL) & 0xFFu))
        return false;
    MOVIE_FLAGS |= 1u;
    GUEST_U32(MOVIE_MODE_VA) = 2;
    return true;
}

void movie_glue_full_screen(void)
{
    uint32_t entry = g_esp;
    g_esp = entry - 4u;
    bool ok = movie_full_screen(g_ecx, g_edx);
    g_esp = entry;
    g_eax = (g_eax & 0xFFFFFF00u) | (ok ? 1u : 0u);
    guest_return(0);
}

/* 0x00122AB0 movie.FullScreen(path): the path made absolute in a local
 * buffer, then 0x00122780; one result. */
void movie_glue_lua_full_screen(void)
{
    uint32_t entry = g_esp;
    uint32_t L = g_ecx;
    uint32_t frame = entry - 0x108u - 4u;     /* sub esp, 0x108; esi */
    uint32_t buf = frame + 8u;                /* the original's [esp+8] after the push */
    uint32_t one = 1;
    g_esp = frame;
    uint32_t name = guest_call(LUA_ARG_STRING_VA, L, g_edx, 1, &one);
    g_esp = frame;
    guest_call(MOVIE_PATH_VA, name, buf, 0, NULL);
    g_esp = frame;
    uint32_t ok = movie_full_screen(buf, g_edx) ? 1u : 0u;
    g_esp = frame;
    guest_call(LUA_PUSH_BOOL_VA, L, g_edx, 1, &ok);
    g_esp = entry;
    g_eax = 1;
    guest_return(0);
}

/* 0x00122850: stop the current player; bit 1 of the flags cleared. The lift
 * carries the flags byte in ecx's low half across the stop calls and leaves
 * edx at its entry value; the callees overwrite ecx before reading it and
 * never read edx, so the entry values are passed through explicitly. */
static void movie_stop(uint32_t entry_ecx, uint32_t entry_edx)
{
    uint8_t flags = *GUEST(const volatile uint8_t, MOVIE_FLAGS_VA);
    flags &= (uint8_t)~2u;
    *GUEST(volatile uint8_t, MOVIE_FLAGS_VA) = flags;
    uint32_t stop_ecx = (entry_ecx & ~0xFFu) | flags;
    if (MOVIE_MODE != 1) {
        guest_call(P2_STOP_VA, stop_ecx, entry_edx, 0, NULL);
        return;
    }
    guest_call(P1_STOP_VA, stop_ecx, entry_edx, 0, NULL);
    if (GUEST_U32(MOVIE_P1_AUX_VA))
        guest_call(P1_AUX_STOP_VA, MOVIE_P1_AUX_OBJ_VA, entry_edx, 0, NULL);
}

void movie_glue_stop(void) { movie_stop(g_ecx, g_edx); guest_return(0); }

/* 0x00122B00 movie.Stop(): no results. */
void movie_glue_lua_stop(void) { movie_stop(g_ecx, g_edx); g_eax = 0; guest_return(0); }
