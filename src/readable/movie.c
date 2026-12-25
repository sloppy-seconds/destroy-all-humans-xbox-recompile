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
#include <stddef.h>

#include <string.h>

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

/* 0x00122970: the game's own stop: movie_stop, then a routine that does nothing in this build. */
#define MOVIE_STOP_VA    0x00122850u
#define MOVIE_NOTHING_VA 0x00029B30u

static void movie_stop_from_game(uint32_t entry_ecx, uint32_t entry_edx)
{
    guest_call(MOVIE_STOP_VA, entry_ecx, entry_edx, 0, NULL);
    guest_thiscall(MOVIE_NOTHING_VA, 0, 0, NULL);
}

/* no arguments (ecx and edx go on as they are); the second call is a tail jump with a plain ret; the
 * caller reads no result */
void movie_glue_stop_from_game(void)
{
    movie_stop_from_game(g_ecx, g_edx);
    guest_return(0);
}

/* 0x00122B00 movie.Stop(): no results. */
void movie_glue_lua_stop(void) { movie_stop(g_ecx, g_edx); g_eax = 0; guest_return(0); }


/* ---- films played by the game's own models: the script library "cin" ([0x00286784], vtable 0x0023611C) and
 * what it lists. The library is every binding's first upvalue. */
#define LUA_UPVALUE_VA        0x00139580u    /* thiscall (index) -> the object behind a userdata */
#define LUA_POP_VA            0x001392D0u    /* thiscall (count) */
#define LUA_POP_ONE_VA        0x001392C0u    /* thiscall () */
#define LUA_PUSH_REFERENCE_VA 0x001391E0u    /* thiscall (reference) */
#define LUA_PUSH_STRING_VA    0x00139130u    /* thiscall (text) */
#define LUA_DEPTH_VA          0x001390A0u    /* thiscall () -> how many values are on the stack */
#define LUA_PUSH_FIELD_VA     0x001392A0u    /* thiscall (table's index, name) */
#define LUA_IS_FUNCTION_VA    0x001393F0u    /* thiscall (index) */
#define LUA_FORGET_VA         0x00139270u    /* thiscall (reference): lua_unref_checked */
#define LUA_REGISTER_VA       0x001392F0u    /* thiscall (table, name, function, upvalue) */
#define CRC_OF_TEXT_VA        0x000D54A0u    /* registers: text, 0 */
#define CIN_LIBRARY_PLACE_VA  0x00286784u
#define CIN_LIBRARY_CLASS_VA  0x0023611Cu
#define CIN_TABLE_NAME_VA     0x00236134u    /* "cin" */
#define CINEMATIC_VTABLE      0x00236100u
#define LUA_NO_FUNCTION       0xFFFFFFFEu
enum { CINEMATIC_SOUNDS = 10 };
enum { CINEMATIC_READY = 1, CINEMATIC_OVER = 3 };

typedef struct { uint32_t next, previous, value; } CinematicLink;
typedef struct { uint32_t next, previous, unknown_0x08; } CinematicList;       /* a link of its own: the end */
typedef struct {
    uint32_t      vtable;
    uint32_t      lua;           /* +0x04 */
    CinematicList cinematics;    /* +0x08 */
    uint32_t      link_offset;   /* +0x14  where a cinematic keeps its CinematicLink */
    int32_t       count;         /* +0x18 */
} CinematicLibrary;
_Static_assert(offsetof(CinematicLibrary, cinematics) == 0x08, "CinematicLibrary layout");
_Static_assert(offsetof(CinematicLibrary, count) == 0x18, "CinematicLibrary layout");

typedef struct {
    uint8_t  is_borrowed;        /* +0x00  the block is not the list's own */
    uint8_t  unknown_0x01[3];
    uint32_t count, capacity;
    uint32_t block;              /* +0x0C  words */
} CinematicWords;
typedef struct { uint32_t vtable, sound; } CinematicSound;
typedef struct {
    uint32_t       vtable;
    uint8_t        unknown_0x04[0x0C];
    CinematicList  actors;       /* +0x10 */
    int32_t        actor_count;  /* +0x1C */
    uint32_t       name_crc;     /* +0x20 */
    char           name[0x20];   /* +0x24 */
    uint32_t       callback;     /* +0x44  a Lua reference, or LUA_NO_FUNCTION */
    uint8_t        unknown_0x48[8];
    CinematicWords parts;        /* +0x50  objects of its own */
    uint8_t        unknown_0x60[0x14];
    uint32_t       state;        /* +0x74  CINEMATIC_... */
    CinematicSound sounds[CINEMATIC_SOUNDS];                                   /* +0x78 */
} Cinematic;
_Static_assert(offsetof(Cinematic, name_crc) == 0x20, "Cinematic layout");
_Static_assert(offsetof(Cinematic, callback) == 0x44, "Cinematic layout");
_Static_assert(offsetof(Cinematic, parts) == 0x50, "Cinematic layout");
_Static_assert(offsetof(Cinematic, state) == 0x74, "Cinematic layout");
_Static_assert(offsetof(Cinematic, sounds) == 0x78, "Cinematic layout");

typedef struct { uint8_t unknown_0x00[4]; uint32_t load; } CinematicLibraryClass;   /* +0x04  (name, film, sound, 2) */
typedef struct { uint8_t unknown_0x00[4]; uint32_t play, stop; } CinematicClass;     /* +0x04  () */
_Static_assert(offsetof(CinematicClass, stop) == 0x08, "CinematicClass layout");

/* a binding's library, taken off the stack */
static uint32_t lua_first_upvalue(uint32_t L)
{
    static const uint32_t k_last = 0xFFFFFFFFu, k_one = 1;
    const uint32_t object = guest_thiscall(LUA_UPVALUE_VA, L, 1, &k_last);
    guest_thiscall(LUA_POP_VA, L, 1, &k_one);
    return object;
}

static uint32_t lua_text_argument(uint32_t L, uint32_t index) { return guest_thiscall(LUA_ARG_STRING_VA, L, 1, &index); }
static void     lua_push_switch(uint32_t L, uint32_t on)      { guest_thiscall(LUA_PUSH_BOOL_VA, L, 1, &on); }

/* the first cinematic of a name, or 0 */
static uint32_t cinematic_find(uint32_t library, uint32_t name_crc)
{
    const uint32_t end = library + (uint32_t)offsetof(CinematicLibrary, cinematics);
    for (uint32_t at = GUEST(const CinematicList, end)->next; at != end; at = GUEST(const CinematicLink, at)->next) {
        const uint32_t cinematic = GUEST(const CinematicLink, at)->value;
        if (GUEST(const Cinematic, cinematic)->name_crc == name_crc)
            return cinematic;
    }
    return 0;
}

static uint32_t cinematic_argument(uint32_t L)
{
    const uint32_t library = lua_first_upvalue(L);
    return cinematic_find(library, guest_call(CRC_OF_TEXT_VA, lua_text_argument(L, 1), 0, 0, NULL));
}

/* 0x001129F0 cin.IsReadyToPlay(name): true or nil */
static uint32_t lua_cin_is_ready(uint32_t L)
{
    const uint32_t cinematic = cinematic_argument(L);
    lua_push_switch(L, cinematic && GUEST(const Cinematic, cinematic)->state == CINEMATIC_READY);
    return 1;
}

/* 0x00112A60 cin.Play(name) */
static uint32_t lua_cin_play(uint32_t L)
{
    const uint32_t cinematic = cinematic_argument(L);
    if (cinematic)
        guest_thiscall(GUEST(const CinematicClass, GUEST_U32(cinematic))->play, cinematic, 0, NULL);
    return 0;
}

/* 0x00112B30 cin.Stop(name) */
static uint32_t lua_cin_stop(uint32_t L)
{
    const uint32_t cinematic = cinematic_argument(L);
    if (cinematic)
        guest_thiscall(GUEST(const CinematicClass, GUEST_U32(cinematic))->stop, cinematic, 0, NULL);
    return 0;
}

/* All three: the Lua state in a register, plain ret, two saved registers; eax = how many results. The state's
 * stack, and what a cinematic does: movie_writes_decline. */
void movie_glue_lua_cin_is_ready(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = lua_cin_is_ready(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void movie_glue_lua_cin_play(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = lua_cin_play(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void movie_glue_lua_cin_stop(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = lua_cin_stop(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00112C90 cin.Load(name): make a cinematic of the two resources with that name and list it; true. False
 * when there is one already or the first resource is not loaded; no value at all, though one is announced,
 * when the library makes none (kept). */
#define CIN_RESOURCES_VA    0x000DAAF0u      /* () -> the resource manager */
#define CIN_FILM_TYPE       0x1A8F3D2Du
#define CIN_SECOND_TYPE     0x1D9D48ECu      /* may be missing */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t find; } CinResourcesClass;                  /* +0x10  (type, name) */
_Static_assert(offsetof(CinResourcesClass, find) == 0x10, "CinResourcesClass layout");

static uint32_t cin_resource_find(uint32_t manager, uint32_t type, uint32_t name_crc)
{
    const uint32_t args[2] = { type, name_crc };
    return guest_thiscall(GUEST(const CinResourcesClass, GUEST_U32(manager))->find, manager, 2, args);
}

static void cinematic_list_append(uint32_t library_va, uint32_t cinematic)
{
    CinematicLibrary *library = GUEST(CinematicLibrary, library_va);
    const uint32_t end = library_va + (uint32_t)offsetof(CinematicLibrary, cinematics), last = library->cinematics.previous;
    const uint32_t link = library->link_offset + cinematic;
    if (link)
        *GUEST(CinematicLink, link) = (CinematicLink){ end, last, cinematic };
    library->cinematics.previous = link;
    GUEST(CinematicLink, last)->next = link;
    library->count++;
}

static uint32_t lua_cin_load(uint32_t L)
{
    const uint32_t library = lua_first_upvalue(L), name = lua_text_argument(L, 1);
    const uint32_t name_crc = guest_call(CRC_OF_TEXT_VA, name, 0, 0, NULL);
    uint32_t manager, film = 0;
    if (!cinematic_find(library, name_crc)) {
        manager = guest_thiscall(CIN_RESOURCES_VA, 0, 0, NULL);
        film = cin_resource_find(manager, CIN_FILM_TYPE, name_crc);
    }
    if (!film) {
        lua_push_switch(L, 0);
        return 1;
    }
    const uint32_t args[4] = { name, film, cin_resource_find(manager, CIN_SECOND_TYPE, name_crc), 2 };
    const uint32_t cinematic = guest_thiscall(GUEST(const CinematicLibraryClass, GUEST_U32(library))->load, library, 4, args);
    if (cinematic) {
        cinematic_list_append(library, cinematic);
        lua_push_switch(L, 1);
    }
    return 1;
}

/* as the three above, with three locals and four saved registers: movie_writes_decline */
void movie_glue_lua_cin_load(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x1Cu;
    g_eax = lua_cin_load(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00112D80: construct the library: an empty list, and the five functions of the table "cin", each with the
 * library as its upvalue. */
typedef struct { uint32_t name_va, function_va; } CinFunction;
static const CinFunction k_cin_functions[] = {
    { 0x0022AD78u, 0x00112C90u },    /* Load */
    { 0x00236124u, 0x001129F0u },    /* IsReadyToPlay */
    { 0x002331BCu, 0x00112A60u },    /* Play */
    { 0x002331A8u, 0x00112AC0u },    /* IsPlaying */
    { 0x0022B7BCu, 0x00112B30u },    /* Stop */
};

static void cinematic_library_construct(uint32_t library_va, uint32_t lua)
{
    const uint32_t end = library_va + (uint32_t)offsetof(CinematicLibrary, cinematics);
    *GUEST(CinematicLibrary, library_va) = (CinematicLibrary){
        CIN_LIBRARY_CLASS_VA, lua, { end, end, 0 }, (uint32_t)sizeof(uint32_t), 0 };
    GUEST_U32(CIN_LIBRARY_PLACE_VA) = library_va;
    for (size_t i = 0; i < sizeof k_cin_functions / sizeof k_cin_functions[0]; i++) {
        const uint32_t args[4] = { CIN_TABLE_NAME_VA, k_cin_functions[i].name_va, k_cin_functions[i].function_va, library_va };
        guest_thiscall(LUA_REGISTER_VA, lua, 4, args);
    }
}

/* thiscall (the Lua state), ret 4; two saved registers; eax = the library. Lua's tables: movie_writes_decline. */
void movie_glue_cinematic_library_construct(void)
{
    const uint32_t entry = g_esp, library = g_ecx, lua = guest_arg(0);
    g_esp = entry - 8u;
    cinematic_library_construct(library, lua);
    g_esp = entry;
    g_eax = library;
    guest_return(4);
}

/* 0x00111B60: get ready to tell a cinematic's script of something: when its callback table has a function of
 * that name, that and the cinematic's own name are left on the Lua stack for the caller to call. Returns how
 * many arguments there are, 1 or 0. With no function the two values pushed go again. */
static uint32_t cinematic_callback_push(uint32_t cinematic_va, uint32_t function_name)
{
    const Cinematic *cinematic = GUEST(const Cinematic, cinematic_va);
    const uint32_t L = GUEST(const CinematicLibrary, GUEST_U32(CIN_LIBRARY_PLACE_VA))->lua;
    const uint32_t callback = cinematic->callback, name = cinematic_va + (uint32_t)offsetof(Cinematic, name);
    if (callback == LUA_NO_FUNCTION)
        return 0;
    guest_thiscall(LUA_PUSH_REFERENCE_VA, L, 1, &callback);
    const uint32_t field[2] = { guest_thiscall(LUA_DEPTH_VA, L, 0, NULL), function_name };
    guest_thiscall(LUA_PUSH_FIELD_VA, L, 2, field);
    const uint32_t top = guest_thiscall(LUA_DEPTH_VA, L, 0, NULL);
    if (guest_thiscall(LUA_IS_FUNCTION_VA, L, 1, &top) & 0xFFu) {
        guest_thiscall(LUA_PUSH_STRING_VA, L, 1, &name);
        return 1;
    }
    guest_thiscall(LUA_POP_ONE_VA, L, 0, NULL);
    guest_thiscall(LUA_POP_ONE_VA, L, 0, NULL);
    return 0;
}

/* thiscall (name), ret 4; two saved registers; eax = 1 or 0. The Lua stack: movie_writes_decline. */
void movie_glue_cinematic_callback_push(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = cinematic_callback_push(g_ecx, name);
    g_esp = entry;
    guest_return(4);
}

/* What an actor is drawn with: the model, which may have levels of detail, and what this actor knows of them. */
#define ACTOR_BLOCK_URGENCY_VA   0x0019FE30u  /* thiscall (priority) */
#define ACTOR_BLOCK_TOUCH_VA     0x0019FDA0u  /* thiscall (key *): what it is loaded in, or 0 */
#define ACTOR_BLOCK_STOP_VA      0x0019FDF0u  /* thiscall (): take back the request for it */
#define ACTOR_LEVEL_READY_VA     0x000F33B0u  /* thiscall (level, state): model_level_ready */
#define ACTOR_LEVEL_REQUEST_VA   0x000F30E0u  /* thiscall (level, priority, state): model_level_request */
enum { ACTOR_MODEL_WITH_LEVELS = 7 };
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t kind;               /* +0x10 */
    uint8_t  unknown_0x14[8];
    uint32_t unknown_0x1C;       /* +0x1C  what the block is touched with */
    uint8_t  unknown_0x20[0x38];
    uint32_t block;              /* +0x58  what the levels are loaded in, or 0 */
} ActorModel;
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t model, state; } ActorNode;
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t node_place; } CinematicActor;               /* +0x28 -> the node's address */
_Static_assert(offsetof(ActorModel, kind) == 0x10, "ActorModel layout");
_Static_assert(offsetof(ActorModel, unknown_0x1C) == 0x1C, "ActorModel layout");
_Static_assert(offsetof(ActorModel, block) == 0x58, "ActorModel layout");
_Static_assert(offsetof(ActorNode, state) == 0x1C, "ActorNode layout");
_Static_assert(offsetof(CinematicActor, node_place) == 0x28, "CinematicActor layout");

static const ActorNode *cinematic_actor_node(uint32_t actor)
{
    return GUEST(const ActorNode, GUEST_U32(GUEST(const CinematicActor, actor)->node_place));
}

/* the actor's model when it has levels of detail, or 0 */
static uint32_t cinematic_actor_model(uint32_t actor)
{
    const uint32_t model = cinematic_actor_node(actor)->model;
    return model && GUEST(const ActorModel, model)->kind == ACTOR_MODEL_WITH_LEVELS ? model : 0;
}

/* is the model's finest level loaded? If not it is asked for, before anything else. */
static bool actor_model_loaded(uint32_t model_va, uint32_t state)
{
    static const uint32_t k_first = 0;
    const ActorModel *model = GUEST(const ActorModel, model_va);
    bool in_memory = true;
    if (model->block) {
        const uint32_t key = model_va + (uint32_t)offsetof(ActorModel, unknown_0x1C);
        guest_thiscall(ACTOR_BLOCK_URGENCY_VA, model->block, 1, &k_first);
        in_memory = guest_thiscall(ACTOR_BLOCK_TOUCH_VA, model->block, 1, &key) != 0;
    }
    if (in_memory) {
        const uint32_t finest[2] = { 0, state };
        if (guest_thiscall(ACTOR_LEVEL_READY_VA, model_va, 2, finest) & 0xFFu)
            return true;
    }
    const uint32_t wanted[3] = { 0, 1, state };
    guest_thiscall(ACTOR_LEVEL_REQUEST_VA, model_va, 3, wanted);
    return false;
}

/* 0x00111C40: are the finest models of all a cinematic's actors loaded? Those that are not are asked for. */
static bool cinematic_models_loaded(uint32_t cinematic)
{
    const uint32_t end = cinematic + (uint32_t)offsetof(Cinematic, actors);
    int32_t wanted = 0, loaded = 0;
    for (uint32_t at = GUEST(const CinematicList, end)->next; at != end; at = GUEST(const CinematicLink, at)->next) {
        const uint32_t actor = GUEST(const CinematicLink, at)->value, model = cinematic_actor_model(actor);
        if (!model)
            continue;
        wanted++;
        if (actor_model_loaded(model, cinematic_actor_node(actor)->state))
            loaded++;
    }
    return loaded == wanted;
}

/* thiscall, plain ret; two locals and four saved registers; the answer fills eax. Disc reads are queued:
 * movie_writes_decline. */
void movie_glue_cinematic_models_loaded(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    const bool loaded = cinematic_models_loaded(g_ecx);
    g_esp = entry;
    g_eax = loaded ? 1u : 0u;
    guest_return(0);
}

/* 0x00112890: destroy a cinematic (vtable 0x00236100): stop it, give up its script callback, send its actors
 * away with what was still being read for them, delete its own objects, let its ten sounds go, the last
 * first, and empty both lists. */
#define CINEMATIC_STOP_VA        0x00111F90u  /* thiscall () */
#define CINEMATIC_WORLD_PLACE_VA 0x00286768u
#define WORLD_DOOM_VA            0x00104E90u  /* thiscall (object): to be deleted at the end of the step */
#define CINEMATIC_WORDS_ERASE_VA 0x00111BD0u  /* thiscall (first, end) */
#define CINEMATIC_SOUND_END_VA   0x000CFB60u  /* thiscall () */
#define CINEMATIC_FREE_VA        0x0006B710u  /* cdecl (block) */
#define ACTOR_LINKS_RELEASE_VA   0x0002EB60u  /* thiscall (place out, first, end) */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t delete_self; } CinematicPartClass;          /* +0x24  (1) */
_Static_assert(offsetof(CinematicPartClass, delete_self) == 0x24, "CinematicPartClass layout");

static void cinematic_actors_dismiss(uint32_t end)
{
    for (uint32_t at = GUEST(const CinematicList, end)->next; at != end; at = GUEST(const CinematicLink, at)->next) {
        const uint32_t model = cinematic_actor_model(GUEST(const CinematicLink, at)->value);
        if (model && GUEST(const ActorModel, model)->block)
            guest_thiscall(ACTOR_BLOCK_STOP_VA, GUEST(const ActorModel, model)->block, 0, NULL);
        guest_thiscall(WORLD_DOOM_VA, GUEST_U32(CINEMATIC_WORLD_PLACE_VA), 1, &GUEST(const CinematicLink, at)->value);
    }
}

static void cinematic_parts_delete(uint32_t parts_va)
{
    static const uint32_t k_free_too = 1;
    const CinematicWords *parts = GUEST(const CinematicWords, parts_va);
    const uint32_t all[2] = { parts->block, parts->block + parts->count * (uint32_t)sizeof(uint32_t) };
    for (uint32_t at = all[0]; at != all[1]; at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t part = GUEST_U32(at);
        if (part)
            guest_thiscall(GUEST(const CinematicPartClass, GUEST_U32(part))->delete_self, part, 1, &k_free_too);
    }
    guest_thiscall(CINEMATIC_WORDS_ERASE_VA, parts_va, 2, all);
}

static void cinematic_destroy(uint32_t cinematic_va, uint32_t place_out)
{
    Cinematic *cinematic = GUEST(Cinematic, cinematic_va);
    const uint32_t actors = cinematic_va + (uint32_t)offsetof(Cinematic, actors);
    const uint32_t parts = cinematic_va + (uint32_t)offsetof(Cinematic, parts);
    const uint32_t sounds = cinematic_va + (uint32_t)offsetof(Cinematic, sounds), state = cinematic->state;
    cinematic->vtable = CINEMATIC_VTABLE;
    if (state != CINEMATIC_OVER)
        guest_thiscall(CINEMATIC_STOP_VA, cinematic_va, 0, NULL);
    const uint32_t callback = cinematic->callback;
    if (callback != LUA_NO_FUNCTION)
        guest_thiscall(LUA_FORGET_VA, GUEST(const CinematicLibrary, GUEST_U32(CIN_LIBRARY_PLACE_VA))->lua, 1, &callback);
    cinematic_actors_dismiss(actors);
    cinematic_parts_delete(parts);
    for (uint32_t i = CINEMATIC_SOUNDS; i-- > 0;)
        guest_thiscall(CINEMATIC_SOUND_END_VA, sounds + i * (uint32_t)sizeof(CinematicSound), 0, NULL);
    const uint32_t left[2] = { cinematic->parts.block, cinematic->parts.block + cinematic->parts.count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(CINEMATIC_WORDS_ERASE_VA, parts, 2, left);
    if (!cinematic->parts.is_borrowed)
        guest_thiscall(CINEMATIC_FREE_VA, 0, 1, &cinematic->parts.block);
    const uint32_t links[3] = { place_out, cinematic->actors.next, actors };
    guest_thiscall(ACTOR_LINKS_RELEASE_VA, actors, 3, links);
}

/* thiscall, plain ret; a local, which takes where the last release ends, and four saved registers; the two
 * callers, destructors, read no result: movie_writes_decline */
void movie_glue_cinematic_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    cinematic_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}


/* ---- the film from step to step */

#define P1_IS_PLAYING_VA 0x00123380u         /* () -> al */
#define P1_CAN_END_VA    0x00123600u         /* () -> al: it is there and on its way out */
#define P2_CAN_END_VA    0x00122CE0u         /* () -> al: the same */
#define P1_STEP_VA       0x00123390u         /* () -> al: it goes on */
#define P2_STEP_VA       0x00122D70u         /* () -> al: it goes on */
enum { MOVIE_PLAYER_1 = 1 };
enum { MOVIE_PAUSED = 2 | 4 };               /* flags: by the script, by the game */
enum { MOVIE_SOUND_PAUSE = 8, MOVIE_SOUND_GO_ON = 0x10 };
typedef struct { uint8_t unknown_0x00[0x46], wanted; } MovieSound;   /* +0x46  MOVIE_SOUND_... */
_Static_assert(offsetof(MovieSound, wanted) == 0x46, "MovieSound layout");

/* Ask the player in use: each has its own routine for everything. */
static bool movie_player_answers(uint32_t player_1_va, uint32_t player_2_va)
{
    return (guest_thiscall(MOVIE_MODE == MOVIE_PLAYER_1 ? player_1_va : player_2_va, 0, 0, NULL) & 0xFFu) != 0;
}

/* 0x00122890: one step of the film, if there is one: its sound is told whether to go on, and the player takes its step
 * unless the film is paused. A film that is ending takes its steps even so. True: the film goes on. */
static bool movie_step(void)
{
    const bool paused = (MOVIE_FLAGS & MOVIE_PAUSED) != 0;
    const uint32_t sound = GUEST_U32(MOVIE_P1_AUX_VA);
    if (sound)
        GUEST(MovieSound, sound)->wanted |= paused ? MOVIE_SOUND_PAUSE : MOVIE_SOUND_GO_ON;
    if ((!movie_player_answers(P1_IS_PLAYING_VA, P2_IS_PLAYING_VA) || paused)
        && !movie_player_answers(P1_CAN_END_VA, P2_CAN_END_VA))
        return false;
    return movie_player_answers(P1_STEP_VA, P2_STEP_VA);
}

/* no arguments, plain ret; the answer in al only; one saved register, given back before the step, which is a tail
 * jump and looks at no arguments */
void movie_glue_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    const bool goes_on = movie_step();
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (goes_on ? 1u : 0u);
    guest_return(0);
}

/* 0x00122950 movie.SetVolume(volume): no results. */
#define LUA_ARG_NUMBER_VA 0x00139510u        /* thiscall (script state), index: the number, on the x87 */
#define MOVIE_VOLUME_SET_VA 0x00122C50u      /* (volume) */

void movie_glue_lua_set_volume(void)
{
    const uint32_t first = 1;
    guest_thiscall(LUA_ARG_NUMBER_VA, g_ecx, 1, &first);
    const float volume = (float)guest_pop_st0();
    uint32_t volume_bits;
    memcpy(&volume_bits, &volume, sizeof volume_bits);
    guest_thiscall(MOVIE_VOLUME_SET_VA, 0, 1, &volume_bits);
    g_eax = 0;                                /* results */
    guest_return(0);
}

/* 0x00122B50: give the scripts the table `movie` and its functions. */
#define LUA_TABLE_FUNCTION_VA 0x001392F0u    /* thiscall (script state): (table's name, name, function, 0) */
#define MOVIE_TABLE_NAME_VA   0x00237028u    /* "movie" */
typedef struct { uint32_t name, function; } MovieBinding;            /* the name is a string of the title's */
static const MovieBinding k_movie_bindings[] = {
    { 0x0022B7C4u, 0x00122980u },            /* Start */
    { 0x0022B7BCu, 0x00122B00u },            /* Stop */
    { 0x002365FCu, 0x00122B10u },            /* Pause */
    { 0x00236168u, 0x00122B20u },            /* Resume */
    { 0x0023701Cu, 0x00122B30u },            /* GamePause */
    { 0x00237010u, 0x00122B40u },            /* GameResume */
    { 0x00237004u, 0x00122AB0u },            /* FullScreen */
    { 0x0023319Cu, 0x00122950u },            /* SetVolume */
    { 0x002331A8u, 0x00122910u },            /* IsPlaying */
    { 0x00236FF8u, 0x00122930u },            /* IsRendering */
};

static void movie_bindings_add(uint32_t script_state)
{
    for (unsigned i = 0; i < sizeof k_movie_bindings / sizeof k_movie_bindings[0]; i++) {
        const uint32_t args[4] = { MOVIE_TABLE_NAME_VA, k_movie_bindings[i].name, k_movie_bindings[i].function, 0 };
        guest_thiscall(LUA_TABLE_FUNCTION_VA, script_state, 4, args);
    }
    guest_thiscall(MOVIE_NOTHING_VA, 0, 0, NULL);
}

/* ecx = the script state; plain ret; one saved register, given back before the last call, a tail jump; the caller reads
 * no result */
void movie_glue_bindings_add(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    movie_bindings_add(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ---- the end of player 2's film */

#define P2_FILM_VA        0x0028681Cu        /* the decoder's film, or 0 */
#define P2_ENDING_VA      0x00286804u        /* steps left until its pictures go; above 0: ending */
#define P2_IMAGE_VA       0x002591C8u        /* what shows the film on the screen */
#define P2_HANDLES_VA     0x00286808u        /* two uint16: the pictures as resources */
#define P2_PICTURES_VA    0x00286810u        /* the same two as D3D textures */
#define IMAGE_HANDLE_SET_VA 0x000E5FF0u      /* thiscall (which, handle) */
#define FILM_CLOSE_VA     0x0020D610u        /* stdcall (film) */
#define FILM_PUSH_BUFFER_VA 0x0020CE10u      /* stdcall (size, kick-off size) */
#define HANDLE_RELEASE_VA 0x000E6430u        /* the handle in cx */
#define D3D_RELEASE_VA    0x001DD3E0u        /* stdcall (resource) */
#define MOVIE_NOT_STARTED_VA 0x00122730u     /* (): clears bit 0 of the flags */
enum { P2_PICTURES = 2, P2_STEPS_TO_END = 2 };

/* 0x00122CA0: end the film, if there is one. Its two pictures stay for two steps more: the last may still be drawn. */
static void film_stop(void)
{
    static const uint32_t no_handle[2] = { 0, 0xFFFFFFFFu }, no_sizes[2] = { 0, 0 };
    if (!GUEST_U32(P2_FILM_VA))
        return;
    guest_thiscall(IMAGE_HANDLE_SET_VA, P2_IMAGE_VA, 2, no_handle);
    const uint32_t film = GUEST_U32(P2_FILM_VA);
    guest_thiscall(FILM_CLOSE_VA, 0, 1, &film);
    guest_thiscall(FILM_PUSH_BUFFER_VA, 0, 2, no_sizes);
    GUEST_U32(P2_FILM_VA) = 0;
    GUEST_U32(P2_ENDING_VA) = P2_STEPS_TO_END;
}

/* no arguments, plain ret, nothing saved; no caller reads a result */
void movie_glue_film_stop(void)
{
    film_stop();
    guest_return(0);
}

/* 0x00122D20: let go of the film's two pictures, and no film is started any more. `passing`: what goes along above the 16
 * bits of a handle, which the release does not read. */
static void film_pictures_release(uint32_t passing)
{
    const uint16_t *handles = GUEST(const uint16_t, P2_HANDLES_VA);
    uint32_t *pictures = GUEST(uint32_t, P2_PICTURES_VA);
    for (int i = 0; i < P2_PICTURES; i++) {
        guest_thiscall(HANDLE_RELEASE_VA, (passing & ~0xFFFFu) | handles[i], 0, NULL);
        const uint32_t picture = pictures[i];
        guest_thiscall(D3D_RELEASE_VA, 0, 1, &picture);
        pictures[i] = 0;
    }
    *GUEST(int16_t, MOVIE_P2_CHANNEL_VA) = -1;
    guest_thiscall(MOVIE_NOT_STARTED_VA, 0, 0, NULL);
}

/* no arguments, plain ret; two saved registers, given back before the last call, a tail jump; the caller reads no
 * result. The second handle goes with whatever the first release left above it, which is not reproduced. */
void movie_glue_film_pictures_release(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    film_pictures_release(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* 0x00122D70: one frame of player 2's film (RAD's Bink): wait until it is due, decode it and copy it into the
 * texture that is not on the screen, then show that one. After the last frame the film is closed, and the last
 * texture stays for two more calls before both are let go. Whether the film goes on. */
#define P2_FILM_VA          0x0028681Cu      /* -> the Bink handle */
#define P2_FRAMES_LEFT_VA   0x00286804u      /* calls left after the film's end */
#define P2_COPY_RESULT_VA   0x00286820u      /* not 0: the copy was skipped */
#define P2_TEXTURES_VA      0x00286810u      /* two, and their handles */
#define P2_HANDLES_VA       0x00286808u      /* int16 */
#define P2_SHOWN_VA         0x002591C8u      /* the holder of the texture shown */
#define P2_LET_GO_VA        0x00122D20u      /* () */
#define P2_HOLD_HANDLE_VA   0x000E5FF0u      /* thiscall (unit, handle) */
#define BINK_WAIT_VA        0x0020C950u      /* stdcall (film): not 0 while it is too early */
#define BINK_DO_FRAME_VA    0x0020CE60u      /* stdcall (film) */
#define BINK_COPY_VA        0x0020CE20u      /* stdcall (film, to, pitch, height, x, y, flags) */
#define BINK_NEXT_FRAME_VA  0x0020D460u      /* stdcall (film) */
#define TEXTURE_LOCK_VA     0x001DC8D0u      /* stdcall (texture, level, out, rectangle, flags) */
#define BINK_COPY_FLAGS     0x80000003u
typedef struct { uint32_t width, height, frames, frame; } BinkFilm;
typedef struct { uint32_t pitch, bits; } LockedTexture;

static uint32_t film_call(uint32_t va)
{
    const uint32_t film = GUEST_U32(P2_FILM_VA);
    return guest_call(va, 0, 0, 1, &film);
}

static void film_frame_copy(uint32_t locked_va)
{
    int16_t *channel = GUEST(int16_t, MOVIE_P2_CHANNEL_VA);
    const uint32_t lock[5] = { GUEST(const uint32_t, P2_TEXTURES_VA)[*channel], 0, locked_va, 0, 0 };
    guest_call(TEXTURE_LOCK_VA, 0, 0, 5, lock);
    const LockedTexture *locked = GUEST(const LockedTexture, locked_va);
    const uint32_t film = GUEST_U32(P2_FILM_VA);
    const uint32_t copy[7] = { film, locked->bits, locked->pitch, GUEST(const BinkFilm, film)->height, 0, 0, BINK_COPY_FLAGS };
    const uint32_t skipped = guest_call(BINK_COPY_VA, 0, 0, 7, copy);
    GUEST_U32(P2_COPY_RESULT_VA) = skipped;
    if (skipped)
        return;
    const uint32_t show[2] = { 0, (uint32_t)(int32_t)GUEST(const int16_t, P2_HANDLES_VA)[*channel] };
    guest_thiscall(P2_HOLD_HANDLE_VA, P2_SHOWN_VA, 2, show);
    *channel = (int16_t)((*channel - 1) & 1);
}

static bool film_step(uint32_t locked_va)
{
    if (GUEST_U32(P2_FRAMES_LEFT_VA)) {
        if (--GUEST_U32(P2_FRAMES_LEFT_VA))
            return true;
        guest_call(P2_LET_GO_VA, 0, 0, 0, NULL);
        return false;
    }
    while (film_call(BINK_WAIT_VA)) { }
    film_call(BINK_DO_FRAME_VA);
    film_frame_copy(locked_va);
    film_call(BINK_NEXT_FRAME_VA);
    const BinkFilm *film = GUEST(const BinkFilm, GUEST_U32(P2_FILM_VA));
    if (film->frame != film->frames)
        return true;
    guest_call(P2_STOP_VA, 0, 0, 0, NULL);
    return false;
}

/* no arguments; plain ret; the locked texture at entry - 8; the callers read al. The film's own buffers and the
 * clock: movie_writes_decline. */
void movie_glue_film_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    const bool goes_on = film_step(entry - 8u);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (goes_on ? 1u : 0u);
    guest_return(0);
}
