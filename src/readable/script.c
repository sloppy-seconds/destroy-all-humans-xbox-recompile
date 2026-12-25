/*
 * What the game gives its scripts: the native functions of the libraries `currency`, `environment`,
 * `fear`, `hud.radar`, `instance`, `landing` and `mag`, how those libraries are registered, and the
 * script side of object instances and of the conditions the HUD shows.
 *
 * The interpreter is Lua 4.0. A native function is a routine with the script state in its first
 * register argument; it reads its arguments from the script's stack and returns how many results it
 * pushed. Several names may share one native: the name's hash is then bound to the function (its
 * upvalue) and is what the native switches on.
 *
 * Every routine here calls into the interpreter, which allocates, collects and raises errors as it sees
 * fit: what they write has no bound, so their writes function declines (-1) and they are checked with
 * DAH_READABLE=trace.
 */
#include "readable.h"

#include <stdbool.h>
#include <string.h>
#include "types/lists.h"

int script_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* ---------------------------------------------------------------- the interpreter
 * All take the state as `this` and pop their own arguments. */
#define SCRIPT_GET_TOP_VA       0x001390A0u  /* () -> how many values are on the stack */
#define SCRIPT_PUSH_COPY_VA     0x001390B0u  /* (index) */
#define SCRIPT_REMOVE_VA        0x001390C0u  /* (index) */
#define SCRIPT_PUSH_BOOL_VA     0x001390D0u  /* (byte): 1 or nil */
#define SCRIPT_PUSH_NIL_VA      0x001390F0u
#define SCRIPT_PUSH_INTEGER_VA  0x00139100u  /* (int) */
#define SCRIPT_PUSH_FLOAT_VA    0x00139120u  /* (float) */
#define SCRIPT_PUSH_STRING_VA   0x00139130u  /* (string) */
#define SCRIPT_PUSH_OBJECT_VA   0x00139140u  /* (id): a tagged value, nil for 0 */
#define SCRIPT_NEW_TABLE_VA     0x001391A0u
#define SCRIPT_PUSH_GLOBALS_VA  0x001391D0u
#define SCRIPT_PUSH_KEPT_VA     0x001391E0u  /* (reference) */
#define SCRIPT_SET_FIELD_VA     0x001391F0u  /* (index of the table): takes key and value */
#define SCRIPT_KEEP_TOP_VA      0x00139200u  /* (lock) -> a reference to the value taken off the top */
#define SCRIPT_CALL_VA          0x00139210u  /* (arguments, results) */
#define SCRIPT_NEXT_VA          0x00139280u  /* (index of the table) -> 0 at the end; else key and value pushed */
#define SCRIPT_TABLE_SIZE_VA    0x00139290u  /* (index of the table) */
#define SCRIPT_PUSH_NAMED_VA    0x001392A0u  /* (index of the table, name) */
#define SCRIPT_POP_ONE_VA       0x001392C0u
#define SCRIPT_POP_VA           0x001392D0u  /* (how many) */
#define SCRIPT_FORGET_VA        0x00139270u  /* (reference), nothing for a negative one */
#define SCRIPT_BIND_ALL_VA      0x001393B0u  /* (library, list of ScriptBinding, how many) */
#define SCRIPT_IS_FUNCTION_VA   0x001393F0u  /* (index) -> al */
#define SCRIPT_IS_STRING_VA     0x00139410u  /* (index) -> al */
#define SCRIPT_IS_NUMBER_VA     0x00139430u  /* (index) -> al */
#define SCRIPT_IS_TABLE_VA      0x00139450u  /* (index) -> al */
#define SCRIPT_IS_NIL_VA        0x00139490u  /* (index) -> al */
#define SCRIPT_IS_ABSENT_VA     0x001394B0u  /* (index) -> al */
#define SCRIPT_INTEGER_VA       0x001394F0u  /* (index) */
#define SCRIPT_NUMBER_VA        0x00139510u  /* (index) -> ST0 */
#define SCRIPT_STRING_VA        0x00139520u  /* (index) */
#define SCRIPT_KEEP_FUNCTION_VA 0x00139530u  /* (index) -> a reference, or -2 when it is no function */
#define SCRIPT_BOUND_NAME_VA    0x00139580u  /* (index) -> the name's hash bound to the running native */
#define SCRIPT_BIND_ONE_VA      0x001395F0u  /* (name, function): into the table on the top */
#define SCRIPT_LIBRARY_VA       0x00139880u  /* (name): push the library's table, made if need be */

#define SCRIPT_NAME_HASH_VA     0x000D54A0u  /* registers: string, seed */
#define SCRIPT_ALLOC_VA         0x0006B6F0u  /* cdecl (bytes) */
#define SCRIPT_FREE_VA          0x0006B710u  /* cdecl (block) */
#define SCRIPT_TABLE_FIND_VA    0x0010E290u  /* thiscall on a slot table: (out, key address) */
#define SCRIPT_SLOT_MISSING     0xA00FA00Fu  /* what it finds when there is none */
#define SCRIPT_WORLD_VA         0x00286768u
#define SCRIPT_RESOURCES_VA     0x0028677Cu
#define SCRIPT_REGION_BY_ID_VA  0x00110570u  /* thiscall on the resources: (id) -> the region, or 0 */
#define SCRIPT_TYPE_STORE_VA    0x000DAAF0u  /* () -> the store of the game's typed data */

enum { SCRIPT_TOP = -1, SCRIPT_KEEP_LOCKED = 1, SCRIPT_ALL_RESULTS = -1 };
#define SCRIPT_NO_FUNCTION (-2)              /* the reference that stands for no function */

/* the world's own script state */
typedef struct { uint8_t unknown_0x0000[0x3048]; uint32_t script; } ScriptWorld;               /* +0x3048 */
_Static_assert(offsetof(ScriptWorld, script) == 0x3048, "ScriptWorld layout");
static uint32_t world_script(void) { return GUEST(const ScriptWorld, GUEST_U32(SCRIPT_WORLD_VA))->script; }

static uint32_t script_ask(uint32_t va, uint32_t L, int32_t argument)
{
    const uint32_t word = (uint32_t)argument;
    return guest_thiscall(va, L, 1, &word);
}
static bool script_test(uint32_t va, uint32_t L, int32_t index) { return (uint8_t)script_ask(va, L, index) != 0; }
static bool script_is_string(uint32_t L, int32_t index) { return script_test(SCRIPT_IS_STRING_VA, L, index); }
static bool script_is_number(uint32_t L, int32_t index) { return script_test(SCRIPT_IS_NUMBER_VA, L, index); }
static bool script_is_nil(uint32_t L, int32_t index) { return script_test(SCRIPT_IS_NIL_VA, L, index); }
static bool script_is_function(uint32_t L, int32_t index) { return script_test(SCRIPT_IS_FUNCTION_VA, L, index); }
static int32_t script_integer(uint32_t L, int32_t index) { return (int32_t)script_ask(SCRIPT_INTEGER_VA, L, index); }
static uint32_t script_string(uint32_t L, int32_t index) { return script_ask(SCRIPT_STRING_VA, L, index); }
static float script_number(uint32_t L, int32_t index)
{
    script_ask(SCRIPT_NUMBER_VA, L, index);
    return (float)guest_pop_st0();
}
static int32_t script_top(uint32_t L) { return (int32_t)guest_thiscall(SCRIPT_GET_TOP_VA, L, 0, NULL); }
static uint32_t name_hash(uint32_t string) { return guest_call(SCRIPT_NAME_HASH_VA, string, 0, 0, NULL); }
static uint32_t script_hash(uint32_t L, int32_t index) { return name_hash(script_string(L, index)); }
static void script_push_integer(uint32_t L, int32_t value) { script_ask(SCRIPT_PUSH_INTEGER_VA, L, value); }
static void script_push_kept(uint32_t L, int32_t reference) { script_ask(SCRIPT_PUSH_KEPT_VA, L, reference); }
static void script_push_object(uint32_t L, uint32_t id) { guest_thiscall(SCRIPT_PUSH_OBJECT_VA, L, 1, &id); }
static void script_push_string(uint32_t L, uint32_t string) { guest_thiscall(SCRIPT_PUSH_STRING_VA, L, 1, &string); }
static void script_push_nil(uint32_t L) { guest_thiscall(SCRIPT_PUSH_NIL_VA, L, 0, NULL); }
static void script_pop_one(uint32_t L) { guest_thiscall(SCRIPT_POP_ONE_VA, L, 0, NULL); }
static void script_push_place(uint32_t L, uint32_t place_va)
{
    for (int axis = 0; axis < 3; axis++)
        guest_thiscall(SCRIPT_PUSH_FLOAT_VA, L, 1, &GUEST(const uint32_t, place_va)[axis]);
}
static void script_push_named(uint32_t L, int32_t table, uint32_t name)
{
    const uint32_t arguments[2] = { (uint32_t)table, name };
    guest_thiscall(SCRIPT_PUSH_NAMED_VA, L, 2, arguments);
}
static void script_run(uint32_t L, int32_t arguments, int32_t results)
{
    const uint32_t counts[2] = { (uint32_t)arguments, (uint32_t)results };
    guest_thiscall(SCRIPT_CALL_VA, L, 2, counts);
}

/* An argument that switches something: `absent` when it is not there, off for nil, else on. */
static bool script_switch(uint32_t L, int32_t index, bool absent)
{
    if (script_test(SCRIPT_IS_ABSENT_VA, L, index))
        return absent;
    return !script_is_nil(L, index);
}

/* Which of its names the running native was called by; the name is taken off the stack. */
static uint32_t script_called_name(uint32_t L)
{
    const uint32_t name = script_ask(SCRIPT_BOUND_NAME_VA, L, SCRIPT_TOP);
    script_ask(SCRIPT_POP_VA, L, 1);
    return name;
}

/* ---------------------------------------------------------------- registering a library */
typedef struct { uint32_t name, function, name_hash; } ScriptBinding;

/* 0x0005A1E0, 0x0005BC20, 0x0006ABA0, 0x0006B640: give a library the natives of a list. */
#define CURRENCY_BINDINGS_VA 0x0022A078u
#define FEAR_BINDINGS_VA     0x0022A598u
#define INSTANCE_BINDINGS_VA 0x0022B218u
#define MAG_BINDINGS_VA      0x0022B4C0u
enum { CURRENCY_BINDINGS = 10, FEAR_BINDINGS = 11, INSTANCE_BINDINGS = 26, MAG_BINDINGS = 4 };

static void library_bind(uint32_t L, uint32_t library, uint32_t bindings, uint32_t count)
{
    const uint32_t arguments[3] = { library, bindings, count };
    guest_thiscall(SCRIPT_BIND_ALL_VA, L, 3, arguments);
}

/* stdcall (state, library name), ret 8; 0x0005CB60 reads no result */
void script_glue_currency_register(void)
{
    library_bind(guest_arg(0), guest_arg(1), CURRENCY_BINDINGS_VA, CURRENCY_BINDINGS);
    guest_return(8);
}
void script_glue_instance_register(void)
{
    library_bind(guest_arg(0), guest_arg(1), INSTANCE_BINDINGS_VA, INSTANCE_BINDINGS);
    guest_return(8);
}

/* the state and the library's name in ecx and edx, plain ret; 0x0005CB60 reads no result */
void script_glue_fear_register(void)
{
    library_bind(g_ecx, g_edx, FEAR_BINDINGS_VA, FEAR_BINDINGS);
    guest_return(0);
}
void script_glue_mag_register(void)
{
    library_bind(g_ecx, g_edx, MAG_BINDINGS_VA, MAG_BINDINGS);
    guest_return(0);
}

/* the other way: the library's table on the stack, and the natives given one at a time */
static void library_open(uint32_t L, uint32_t name)
{
    guest_thiscall(SCRIPT_PUSH_GLOBALS_VA, L, 0, NULL);
    guest_thiscall(SCRIPT_LIBRARY_VA, L, 1, &name);
}
typedef struct { uint32_t name, function; } NamedNative;
static void library_add(uint32_t L, const NamedNative *natives, unsigned count)
{
    for (unsigned i = 0; i < count; i++) {
        const uint32_t arguments[2] = { natives[i].name, natives[i].function };
        guest_thiscall(SCRIPT_BIND_ONE_VA, L, 2, arguments);
    }
}

/* 0x0005AC00: the `environment` library: its states are put back to their defaults, then CreateState and
 * SetParam are given. The library's table stays on the stack (kept). */
#define ENVIRONMENT_STATES_VA     0x00248090u
#define ENVIRONMENT_CONSTRUCT_VA  0x0005A780u  /* thiscall on the states */
#define ENVIRONMENT_LIBRARY_VA    0x0022A42Cu  /* "environment" */
static const NamedNative k_environment_natives[] = {
    { 0x0022A420u, 0x0005A640u },            /* CreateState */
    { 0x00229580u, 0x0005A6A0u },            /* SetParam */
};

static void environment_library_open(uint32_t L)
{
    const uint32_t states = GUEST_U32(ENVIRONMENT_STATES_VA);
    if (states)
        guest_thiscall(ENVIRONMENT_CONSTRUCT_VA, states, 0, NULL);
    library_open(L, ENVIRONMENT_LIBRARY_VA);
    library_add(L, k_environment_natives, 2);
}

/* the state in ecx, plain ret, one saved register; 0x0005CB60 reads no result */
void script_glue_environment_library_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    environment_library_open(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0006B0F0: the `landing` library: the landing zones' object is made in the place kept for it (0x002487A8,
 * already allocated) and joins a list of the world, then the natives are given. */
#define LANDING_VA               0x002487A8u
#define LANDING_VTABLE_VA        0x0022B360u
#define SLOT_OBJECT_CONSTRUCT_VA 0x00111620u   /* thiscall */
#define POOLED_LIST_CONSTRUCT_VA 0x00081140u   /* thiscall on the list: (capacity) */
#define WORLD_LIST_ADD_VA        0x0009E310u   /* thiscall on a list of the world: (object) */
#define LANDING_LIBRARY_VA       0x0022B3E8u   /* "landing" */
enum { LANDING_ZONES = 10 };
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x0C];
    uint8_t  zones[0x28];        /* +0x10 a pooled list */
    uint32_t marker;             /* +0x38 the type of the object that marks a zone */
    uint32_t lock;               /* +0x3C the hash of a name, or 0 */
    uint8_t  unknown_0x40;       /* 1 */
    uint8_t  unknown_0x41[3];
    uint32_t unknown_0x44;       /* 0 */
} LandingZones;
_Static_assert(offsetof(LandingZones, marker) == 0x38, "LandingZones layout");
_Static_assert(offsetof(LandingZones, unknown_0x44) == 0x44, "LandingZones layout");
typedef struct { uint8_t unknown_0x0000[0x30D8]; uint32_t listeners; } ScriptWorldListeners;   /* +0x30D8 */
_Static_assert(offsetof(ScriptWorldListeners, listeners) == 0x30D8, "ScriptWorldListeners layout");
static const NamedNative k_landing_natives[] = {
    { 0x0022B3D8u, 0x0006AD50u },            /* RegisterZone */
    { 0x0022B3C8u, 0x0006ABC0u },            /* SetZoneMarker */
    { 0x0022B3C0u, 0x0006AC10u },            /* SetLock */
    { 0x0022B3B4u, 0x0006AC50u },            /* SetLanded */
    { 0x0022B3A0u, 0x000C7CA0u },            /* PrepareForLanding */
};

static void landing_library_open(uint32_t L)
{
    static const uint32_t capacity = LANDING_ZONES;
    const uint32_t landing_va = GUEST_U32(LANDING_VA);
    if (landing_va) {
        LandingZones *landing = GUEST(LandingZones, landing_va);
        guest_thiscall(SLOT_OBJECT_CONSTRUCT_VA, landing_va, 0, NULL);
        landing->vtable = LANDING_VTABLE_VA;
        guest_thiscall(POOLED_LIST_CONSTRUCT_VA, landing_va + (uint32_t)offsetof(LandingZones, zones), 1, &capacity);
        landing->marker = 0;
        landing->lock = 0;
        landing->unknown_0x40 = 1;
        landing->unknown_0x44 = 0;
        guest_thiscall(WORLD_LIST_ADD_VA,
                       GUEST_U32(SCRIPT_WORLD_VA) + (uint32_t)offsetof(ScriptWorldListeners, listeners), 1, &landing_va);
    }
    library_open(L, LANDING_LIBRARY_VA);
    library_add(L, k_landing_natives, 5);
    script_pop_one(L);
}

/* the state in ecx, plain ret, two saved registers; the last call is a tail jump; no result is read */
void script_glue_landing_library_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    landing_library_open(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ---------------------------------------------------------------- currency
 * What the player has gathered, by denomination (each kind of thing gathered is worth a number), and the
 * bank it is paid into. */
#define CURRENCY_VA             0x0025AC58u
#define CURRENCY_ADD_VA         0x00059EB0u  /* thiscall (name, worth) */
#define CURRENCY_ACCUMULATE_VA  0x00059CE0u  /* thiscall (name's hash, how many) */
#define CURRENCY_GATHERED_VA    0x00059D20u  /* thiscall (name's hash) -> how many */
#define CURRENCY_WORTH_VA       0x00059D50u  /* thiscall -> what all that is gathered is worth */
#define CURRENCY_BANK_VA        0x00059D80u  /* thiscall (name's hash, how many) -> how many were paid in */
#define CURRENCY_SPEND_VA       0x00059DF0u  /* thiscall (sum) -> al: was there enough */
typedef struct { char name[0x40]; uint32_t hash; int32_t worth, gathered; } Denomination;
_Static_assert(sizeof(Denomination) == 0x4C, "Denomination size");
typedef struct {
    uint32_t unknown_0x00;
    uint32_t count;              /* +0x04 */
    uint32_t capacity;           /* +0x08 */
    uint32_t denominations;      /* +0x0C  Denomination[] */
    int32_t  balance;            /* +0x10  what is in the bank */
    int32_t  limit;              /* +0x14  the most it holds */
} CurrencyLedger;
_Static_assert(offsetof(CurrencyLedger, limit) == 0x14, "CurrencyLedger layout");
#define NAME_ADD_DENOMINATION       0x811EC20Au
#define NAME_GET_DENOMINATIONS      0x7FC9750Eu
#define NAME_ACCUMULATE             0x0AC9FBF6u
#define NAME_GET_ACCUMULATED        0x197D5526u
#define NAME_GET_ACCUMULATED_VALUE  0xC45F0673u
#define NAME_BANK                   0x7A686A36u
#define NAME_SPEND                  0xD335A260u
#define NAME_SET_BANK_BALANCE       0xC8C97CEFu
#define NAME_GET_BANK_BALANCE       0xBFAFC090u
#define NAME_SET_BALANCE_LIMIT      0x883F5BEFu

/* not below nothing, nor above the limit (which wins when it is itself below nothing) */
static int32_t balance_within(int32_t balance, int32_t limit)
{
    const int32_t some = balance > 0 ? balance : 0;
    return some <= limit ? some : limit;
}

/* a list of the names, or nil when there are none */
static void currency_push_names(uint32_t L, const CurrencyLedger *ledger)
{
    enum { TABLE_UNDER_PAIR = -3 };
    int32_t number = 1;
    if (ledger->count == 0) {
        script_push_nil(L);
        return;
    }
    guest_thiscall(SCRIPT_NEW_TABLE_VA, L, 0, NULL);
    uint32_t at = ledger->denominations;
    while (at != ledger->denominations + ledger->count * (uint32_t)sizeof(Denomination)) {
        script_push_integer(L, number++);
        script_push_string(L, at + (uint32_t)offsetof(Denomination, name));
        script_ask(SCRIPT_SET_FIELD_VA, L, TABLE_UNDER_PAIR);
        at += (uint32_t)sizeof(Denomination);
    }
}

/* (denomination, how many): the second argument is read before the first */
static uint32_t currency_move(uint32_t L, uint32_t ledger, uint32_t routine)
{
    uint32_t arguments[2];
    arguments[1] = (uint32_t)script_integer(L, 2);
    arguments[0] = script_hash(L, 1);
    return guest_thiscall(routine, ledger, 2, arguments);
}

/* 0x00059F50: all ten natives of `currency`. How many results were pushed. */
static uint32_t currency_native(uint32_t L)
{
    const uint32_t name = script_called_name(L);
    const uint32_t ledger_va = GUEST_U32(CURRENCY_VA);
    CurrencyLedger *ledger = GUEST(CurrencyLedger, ledger_va);
    switch (name) {
    case NAME_ADD_DENOMINATION: {
        uint32_t arguments[2];
        arguments[1] = (uint32_t)script_integer(L, 2);
        arguments[0] = script_string(L, 1);
        guest_thiscall(CURRENCY_ADD_VA, ledger_va, 2, arguments);
        return 0;
    }
    case NAME_GET_DENOMINATIONS:
        currency_push_names(L, ledger);
        return 1;
    case NAME_ACCUMULATE:
        currency_move(L, ledger_va, CURRENCY_ACCUMULATE_VA);
        return 0;
    case NAME_GET_ACCUMULATED: {
        const uint32_t which = script_hash(L, 1);
        script_push_integer(L, (int32_t)guest_thiscall(CURRENCY_GATHERED_VA, ledger_va, 1, &which));
        return 1;
    }
    case NAME_GET_ACCUMULATED_VALUE:
        script_push_integer(L, (int32_t)guest_thiscall(CURRENCY_WORTH_VA, ledger_va, 0, NULL));
        return 1;
    case NAME_BANK:
        script_push_integer(L, (int32_t)currency_move(L, ledger_va, CURRENCY_BANK_VA));
        return 1;
    case NAME_SPEND: {
        const int32_t sum = script_integer(L, 1);
        script_ask(SCRIPT_PUSH_BOOL_VA, L, (int32_t)script_ask(CURRENCY_SPEND_VA, ledger_va, sum));
        return 1;
    }
    case NAME_SET_BANK_BALANCE: {
        const int32_t balance = script_integer(L, 1);
        ledger->balance = balance_within(balance, ledger->limit);
        return 0;
    }
    case NAME_GET_BANK_BALANCE:
        script_push_integer(L, ledger->balance);
        return 1;
    case NAME_SET_BALANCE_LIMIT: {           /* gives back the limit there was */
        const int32_t limit = script_integer(L, 1), before = ledger->limit;
        ledger->limit = limit;
        ledger->balance = balance_within(ledger->balance, limit);
        script_push_integer(L, before);
        return 1;
    }
    default:
        return 0;
    }
}

/* the state in ecx, plain ret, four saved registers; the result is a count */
void script_glue_currency_native(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    const uint32_t results = currency_native(g_ecx);
    g_esp = entry;
    g_eax = results;
    guest_return(0);
}

/* ---------------------------------------------------------------- environment */
enum { ENVIRONMENT_STATES = 10 };
typedef struct {
    uint32_t name;               /* +0x00 the hash CreateState was given, 0 for a free one */
    float    rain_strength;      /* +0x04 */
    float    surface_water;      /* +0x08 */
    float    unknown_0x0C;       /* +0x0C the parameter whose name hashes to 134B7231 */
    float    light_level;        /* +0x10 */
    uint8_t  night;              /* +0x14 */
    uint8_t  unknown_0x15[3];
} EnvironmentState;
_Static_assert(sizeof(EnvironmentState) == 0x18, "EnvironmentState size");
typedef struct { uint8_t unknown_0x00[0x10]; EnvironmentState state[ENVIRONMENT_STATES]; } EnvironmentStates;
_Static_assert(offsetof(EnvironmentStates, state) == 0x10, "EnvironmentStates layout");
#define PARAM_LIGHT_LEVEL    0x53C40C0Eu
#define PARAM_NIGHT          0x00125DA2u
#define PARAM_134B7231       0x134B7231u
#define PARAM_SURFACE_WATER  0x62D385FCu
#define PARAM_RAIN_STRENGTH  0xB667352Au

/* 0x0005A6A0: environment.SetParam(state, name, value). Night is on when no value is given. */
static uint32_t environment_set_param(uint32_t L)
{
    enum { ARG_STATE = 1, ARG_NAME, ARG_VALUE };
    const int32_t which = script_integer(L, ARG_STATE);
    if (which < 0 || which >= ENVIRONMENT_STATES)
        return 0;
    EnvironmentState *state = &GUEST(EnvironmentStates, GUEST_U32(ENVIRONMENT_STATES_VA))->state[which];
    switch (script_hash(L, ARG_NAME)) {
    case PARAM_LIGHT_LEVEL:   state->light_level = script_number(L, ARG_VALUE); break;
    case PARAM_NIGHT:         state->night = script_switch(L, ARG_VALUE, true); break;
    case PARAM_134B7231:      state->unknown_0x0C = script_number(L, ARG_VALUE); break;
    case PARAM_SURFACE_WATER: state->surface_water = script_number(L, ARG_VALUE); break;
    case PARAM_RAIN_STRENGTH: state->rain_strength = script_number(L, ARG_VALUE); break;
    default: break;
    }
    return 0;
}

/* the state in ecx, plain ret, two saved registers; the result is a count, always 0 */
void script_glue_environment_set_param(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    const uint32_t results = environment_set_param(g_ecx);
    g_esp = entry;
    g_eax = results;
    guest_return(0);
}

/* ---------------------------------------------------------------- fear
 * The level of alarm in a place (level_set in timing.c keeps the same object). */
#define FEAR_KEEPER_VA           0x0025B140u
#define FEAR_SET_LEVEL_VA        0x0005AF90u  /* thiscall (level) */
#define FEAR_SET_RANGE_VA        0x0005B490u  /* thiscall (lowest, highest) */
#define FEAR_ADD_LEVEL_VA        0x0005B820u  /* thiscall (setting, float) */
#define FEAR_SET_INACTIVE_VA     0x0005AC70u  /* thiscall (seconds): the time there is and the time left */
#define FEAR_SET_REMOVAL_VA      0x0005AC80u  /* thiscall (seconds), the same */
#define FLOAT_LARGER_VA          0x000144C0u  /* stdcall (a, b) -> ST0 */
typedef struct {
    uint32_t unknown_0x00;
    int32_t  level;              /* +0x04 */
    uint8_t  unknown_0x08[0x1C];
    int32_t  levels;             /* +0x24 how many there are */
    uint8_t  unknown_0x28[0x38];
    int32_t  aware;              /* +0x60 */
    int32_t  aware_pending;      /* +0x64 */
    uint8_t  unknown_0x68[0x24];
    float    effect_period;      /* +0x8C */
    float    effect_ramping;     /* +0x90 */
} FearKeeper;
_Static_assert(offsetof(FearKeeper, levels) == 0x24, "FearKeeper layout");
_Static_assert(offsetof(FearKeeper, aware) == 0x60, "FearKeeper layout");
_Static_assert(offsetof(FearKeeper, effect_period) == 0x8C, "FearKeeper layout");
#define NAME_GET_AWARENESS          0x2977B28Du
#define NAME_GET_PENDING_AWARENESS  0xB2EAEA4Eu
#define NAME_ADD_FEAR_LEVEL         0x7DDFA26Eu
#define NAME_SET_FEAR_RANGE         0x68C01DEAu
#define NAME_SET_FEAR_INACTIVE      0x1C39F9A9u
#define NAME_SET_FEAR_REMOVAL       0x40940752u
#define NAME_SET_FEAR_LEVEL         0xDBF23824u
#define NAME_GET_FEAR_LEVEL         0xBB47845Cu
#define NAME_GET_FEAR_LEVEL_COUNT   0xBC035826u
#define NAME_SET_EFFECT_PERIOD      0x4F67278Bu
#define NAME_SET_EFFECT_RAMPING     0xC508425Cu

/* a time given by the script, not below 0 */
static void fear_set_time(uint32_t L, uint32_t keeper, uint32_t setter)
{
    if (!script_is_number(L, 1))
        return;
    const float larger_of[2] = { script_number(L, 1), 0.0f };
    uint32_t words[2];
    memcpy(words, larger_of, sizeof words);
    guest_thiscall(FLOAT_LARGER_VA, 0, 2, words);
    const float seconds = (float)guest_pop_st0();
    memcpy(words, &seconds, sizeof seconds);
    guest_thiscall(setter, keeper, 1, words);
}

/* two numbers; either of them being one is enough (kept) */
static bool fear_has_numbers(uint32_t L) { return script_is_number(L, 1) || script_is_number(L, 2); }

/* 0x0005BA00: all eleven natives of `fear`. How many results were pushed. */
static uint32_t fear_native(uint32_t L)
{
    const uint32_t keeper_va = GUEST_U32(FEAR_KEEPER_VA);
    FearKeeper *keeper = GUEST(FearKeeper, keeper_va);
    uint32_t arguments[2];
    switch (script_called_name(L)) {
    case NAME_GET_AWARENESS:         script_push_integer(L, keeper->aware); return 1;
    case NAME_GET_PENDING_AWARENESS: script_push_integer(L, keeper->aware_pending); return 1;
    case NAME_GET_FEAR_LEVEL:        script_push_integer(L, keeper->level); return 1;
    case NAME_GET_FEAR_LEVEL_COUNT:  script_push_integer(L, keeper->levels); return 1;
    case NAME_SET_FEAR_INACTIVE:     fear_set_time(L, keeper_va, FEAR_SET_INACTIVE_VA); return 0;
    case NAME_SET_FEAR_REMOVAL:      fear_set_time(L, keeper_va, FEAR_SET_REMOVAL_VA); return 0;
    case NAME_SET_EFFECT_PERIOD:     keeper->effect_period = script_number(L, 1); return 0;
    case NAME_SET_EFFECT_RAMPING:    keeper->effect_ramping = script_number(L, 1); return 0;
    case NAME_SET_FEAR_LEVEL:
        if (script_is_number(L, 1))
            script_ask(FEAR_SET_LEVEL_VA, keeper_va, script_integer(L, 1));
        return 0;
    case NAME_SET_FEAR_RANGE:
        if (fear_has_numbers(L)) {
            arguments[1] = (uint32_t)script_integer(L, 2);
            arguments[0] = (uint32_t)script_integer(L, 1);
            guest_thiscall(FEAR_SET_RANGE_VA, keeper_va, 2, arguments);
        }
        return 0;
    case NAME_ADD_FEAR_LEVEL:
        if (fear_has_numbers(L)) {
            const float second = script_number(L, 2);
            memcpy(&arguments[1], &second, sizeof second);
            arguments[0] = (uint32_t)script_integer(L, 1);
            guest_thiscall(FEAR_ADD_LEVEL_VA, keeper_va, 2, arguments);
        }
        return 0;
    default:
        return 0;
    }
}

/* the state in ecx, plain ret, three saved registers; the result is a count */
void script_glue_fear_native(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    const uint32_t results = fear_native(g_ecx);
    g_esp = entry;
    g_eax = results;
    guest_return(0);
}

/* ---------------------------------------------------------------- hud.radar
 * What the radar shows, in three lists of ten: regions of the world, tags (of single objects) and groups
 * (of objects); view.c draws them (0x00060CA0). Each entry has an icon, how far off it still shows, and a
 * switch. */
#define RADAR_LISTS_VA        0x0025B160u
#define RADAR_LIBRARY_VA      0x0022AA50u      /* "hud.radar" */
#define REGION_LIST_INIT_VA   0x000FD6F0u      /* thiscall (capacity): a pooled list of 28-byte nodes */
#define MARK_LIST_INIT_VA     0x00061320u      /* thiscall (capacity): a pooled list of 24-byte nodes */
#define RADAR_ANY_DISTANCE    3.40282347e+38f
enum { RADAR_REGIONS, RADAR_TAGS, RADAR_GROUPS, RADAR_LISTS, RADAR_LIST_ROOM = 10 };
typedef struct { uint32_t icon; float range; uint32_t flag_word; } RadarMark;     /* the flag is the low byte */
_Static_assert(sizeof(RadarMark) == 0x0C, "RadarMark size");
typedef struct {
    uint32_t  next, prev;        /* the ring's head is the list itself */
    RadarMark mark;              /* +0x08 */
    uint32_t  id;                /* +0x14 the hash of the name it was added by */
    uint32_t  region;            /* +0x18 in a region's node only: the other nodes are 24 bytes */
} RadarNode;
_Static_assert(offsetof(RadarNode, region) == 0x18, "RadarNode layout");
typedef struct {
    uint32_t next, prev;
    uint32_t length;             /* +0x08 */
    uint32_t capacity;           /* +0x0C */
    uint8_t  unknown_0x10[0x0C];
    uint32_t free;               /* +0x1C */
    uint32_t taken;              /* +0x20 */
} RadarList;
_Static_assert(sizeof(RadarList) == 0x24, "RadarList size");
typedef struct {
    RadarList list[RADAR_LISTS];
    float     unknown_0x6C;      /* +0x6C, +0x70: 0 and 1; the radar's north */
    float     unknown_0x70;
} RadarLists;
_Static_assert(offsetof(RadarLists, unknown_0x6C) == 0x6C, "RadarLists layout");
_Static_assert(sizeof(RadarLists) == 0x74, "RadarLists size");

static uint32_t radar_list_now(int which)
{
    return GUEST_U32(RADAR_LISTS_VA) + (uint32_t)offsetof(RadarLists, list) + (uint32_t)which * (uint32_t)sizeof(RadarList);
}

/* the node of an id, or 0 */
static uint32_t radar_find(uint32_t list_va, uint32_t id)
{
    for (uint32_t at = GUEST(const RadarList, list_va)->next; at != list_va; at = GUEST(const RadarNode, at)->next)
        if (GUEST(const RadarNode, at)->id == id)
            return at;
    return 0;
}

/* The mark a script describes: (id, icon, range or nothing, a switch or nothing). It is made in the frame:
 * the three bytes above the flag are what the stack held (kept). */
static void radar_mark_from_script(uint32_t L, RadarMark *mark, bool flag_when_absent)
{
    enum { ARG_ICON = 2, ARG_RANGE, ARG_FLAG };
    const uint32_t icon = script_hash(L, ARG_ICON);
    const float range = script_is_number(L, ARG_RANGE) ? script_number(L, ARG_RANGE) : RADAR_ANY_DISTANCE;
    const uint8_t flag = script_switch(L, ARG_FLAG, flag_when_absent);
    mark->icon = icon;
    mark->range = range;
    memcpy(&mark->flag_word, &flag, sizeof flag);
}

/* put a mark at the end of a list, in a node of the list's own; returns the node */
static uint32_t radar_append(uint32_t list_va, const RadarMark *mark, uint32_t id)
{
    RadarList *list = GUEST(RadarList, list_va);
    const uint32_t last = list->prev, node_va = list->free;
    RadarNode *node = GUEST(RadarNode, node_va);
    list->length++;
    list->free = node->next;
    node->mark = *mark;
    node->next = list_va;
    node->prev = last;
    node->id = id;
    list->prev = node_va;
    GUEST(RadarNode, last)->next = node_va;
    list->taken++;
    return node_va;
}

static bool radar_has_room_for(uint32_t list_va, uint32_t id)
{
    const RadarList *list = GUEST(const RadarList, list_va);
    return !radar_find(list_va, id) && list->length != list->capacity;
}

/* 0x00061500: hud.radar.AddRegion(region, icon, range, flag): a region the world has, once. */
static void radar_add_region(uint32_t L, RadarMark *mark)
{
    const uint32_t id = script_hash(L, 1);
    const uint32_t region = guest_thiscall(SCRIPT_REGION_BY_ID_VA, GUEST_U32(SCRIPT_RESOURCES_VA), 1, &id);
    if (!region || !radar_has_room_for(radar_list_now(RADAR_REGIONS), id))
        return;
    radar_mark_from_script(L, mark, true);
    const uint32_t node = radar_append(radar_list_now(RADAR_REGIONS), mark, id);
    GUEST(RadarNode, node)->region = region;
}

/* 0x00061620, 0x00061720: hud.radar.AddTag, AddGroup (name, icon, range, flag). With no fourth argument a
 * tag's flag is on and a group's off. */
static void radar_add_named(uint32_t L, RadarMark *mark, int which, bool flag_when_absent)
{
    const uint32_t id = script_hash(L, 1);
    if (!radar_has_room_for(radar_list_now(which), id))
        return;
    radar_mark_from_script(L, mark, flag_when_absent);
    radar_append(radar_list_now(which), mark, id);
}

/* the state in ecx, plain ret, no results; the mark lies in the frame above four or three saved registers */
void script_glue_radar_add_region(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x30u;
    radar_add_region(g_ecx, GUEST(RadarMark, entry - 0x14u));
    g_esp = entry;
    g_eax = 0;
    guest_return(0);
}
void script_glue_radar_add_tag(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x20u;
    radar_add_named(g_ecx, GUEST(RadarMark, entry - 0x10u), RADAR_TAGS, true);
    g_esp = entry;
    g_eax = 0;
    guest_return(0);
}
void script_glue_radar_add_group(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x20u;
    radar_add_named(g_ecx, GUEST(RadarMark, entry - 0x10u), RADAR_GROUPS, false);
    g_esp = entry;
    g_eax = 0;
    guest_return(0);
}

/* 0x00061380: hud.radar.RemoveRegion(region) */
static void radar_remove_region(uint32_t L)
{
    const uint32_t id = script_hash(L, 1);
    const uint32_t list_va = radar_list_now(RADAR_REGIONS), node_va = radar_find(list_va, id);
    if (!node_va)
        return;
    RadarList *list = GUEST(RadarList, list_va);
    RadarNode *node = GUEST(RadarNode, node_va);
    GUEST(RadarNode, node->prev)->next = node->next;
    GUEST(RadarNode, node->next)->prev = node->prev;
    node->prev = 0;
    list->length--;
    node->next = list->free;
    list->free = node_va;
    list->taken--;
}

/* the state in ecx, plain ret, one saved register, no results */
void script_glue_radar_remove_region(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    radar_remove_region(g_ecx);
    g_esp = entry;
    g_eax = 0;
    guest_return(0);
}

/* 0x00061820: make the radar's three lists and give scripts the `hud.radar` library. */
static const NamedNative k_radar_natives[] = {
    { 0x0022AA48u, 0x00061620u },            /* AddTag */
    { 0x0022AA3Cu, 0x000613E0u },            /* RemoveTag */
    { 0x0022AA30u, 0x00061500u },            /* AddRegion */
    { 0x0022AA20u, 0x00061380u },            /* RemoveRegion */
    { 0x0022AA14u, 0x00061720u },            /* AddGroup */
    { 0x0022AA08u, 0x00061440u },            /* RemoveGroup */
    { 0x00229578u, 0x000614A0u },            /* Reset */
    { 0x0022A9FCu, 0x00060670u },            /* SetNorth */
};

static void radar_library_open(uint32_t L)
{
    static const uint32_t bytes = (uint32_t)sizeof(RadarLists), capacity = RADAR_LIST_ROOM;
    const uint32_t lists = guest_thiscall(SCRIPT_ALLOC_VA, L, 1, &bytes);
    if (lists) {
        const uint32_t first = lists + (uint32_t)offsetof(RadarLists, list), each = (uint32_t)sizeof(RadarList);
        guest_thiscall(REGION_LIST_INIT_VA, first + RADAR_REGIONS * each, 1, &capacity);
        guest_thiscall(MARK_LIST_INIT_VA, first + RADAR_TAGS * each, 1, &capacity);
        guest_thiscall(MARK_LIST_INIT_VA, first + RADAR_GROUPS * each, 1, &capacity);
        GUEST(RadarLists, lists)->unknown_0x6C = 0.0f;
        GUEST(RadarLists, lists)->unknown_0x70 = 1.0f;
    }
    GUEST_U32(RADAR_LISTS_VA) = lists;
    library_open(L, RADAR_LIBRARY_VA);
    library_add(L, k_radar_natives, 8);
    script_pop_one(L);
}

/* the state in ecx, plain ret, two saved registers; the last call is a tail jump; no result is read */
void script_glue_radar_library_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    radar_library_open(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0005E630: when the game's scripts end: take the radar's and the HUD's functions off the game's lists. */
#define RADAR_SCRIPTS_END_VA 0x0005EA70u     /* () also deletes the radar's lists */
#define HUD_SCRIPTS_END_VA   0x00062DC0u     /* () */
static void hud_scripts_end(void)
{
    guest_call(RADAR_SCRIPTS_END_VA, 0, 0, 0, NULL);
    guest_call(HUD_SCRIPTS_END_VA, 0, 0, 0, NULL);
}

/* no arguments, plain ret; the second call is a tail jump; the shutdown 0x0005D3F0 reads no result */
void script_glue_hud_scripts_end(void)
{
    hud_scripts_end();
    guest_return(0);
}

/* ---------------------------------------------------------------- landing: two of its natives */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t find; uint8_t unknown_0x14[0x10]; uint32_t name_of; } TypeStoreVtable;
_Static_assert(offsetof(TypeStoreVtable, find) == 0x10, "TypeStoreVtable layout");      /* (kind, id) -> data or 0 */
_Static_assert(offsetof(TypeStoreVtable, name_of) == 0x24, "TypeStoreVtable layout");   /* (hash) */
#define DATA_TYPE          0x1D9D48ECu       /* "type": the type of an object */
#define DATA_BEHAVIOR      0xBC1CE62Du       /* "behavior" */
#define TYPE_ZONE_MARKER   0x247E4E97u       /* the first word of the only kind of type a zone takes */

/* 0x0006ABC0: landing.SetZoneMarker(type): only a type of the right kind is taken. */
static void landing_set_zone_marker(uint32_t L)
{
    const uint32_t name = script_string(L, 1);
    const uint32_t store = guest_call(SCRIPT_TYPE_STORE_VA, 0, 0, 0, NULL);
    const uint32_t vtable = GUEST_U32(store);
    const uint32_t wanted[2] = { DATA_TYPE, name_hash(name) };
    const uint32_t type = guest_thiscall(GUEST(const TypeStoreVtable, vtable)->find, store, 2, wanted);
    if (type && GUEST_U32(type) == TYPE_ZONE_MARKER)
        GUEST(LandingZones, GUEST_U32(LANDING_VA))->marker = type;
}

/* the state in ecx, plain ret, three saved registers, no results */
void script_glue_landing_set_zone_marker(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    landing_set_zone_marker(g_ecx);
    g_esp = entry;
    g_eax = 0;
    guest_return(0);
}

/* 0x0006AC10: landing.SetLock(name), or nothing to take the lock off */
static void landing_set_lock(uint32_t L)
{
    const uint32_t lock = script_is_string(L, 1) ? script_hash(L, 1) : 0;
    GUEST(LandingZones, GUEST_U32(LANDING_VA))->lock = lock;
}

/* the state in ecx, plain ret, one saved register, no results */
void script_glue_landing_set_lock(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    landing_set_lock(g_ecx);
    g_esp = entry;
    g_eax = 0;
    guest_return(0);
}

/* ---------------------------------------------------------------- mag: a list of rules */
#define MAG_RULES_VA        0x0025B1C8u      /* made by 0x0006B470: a word, then a ring */
#define MAG_RULE_INSERT_VA  0x0006B410u      /* thiscall on the ring: (out, before, rule) */
#define NAME_APPEND_RULE    0x0E433B3Eu
#define NAME_PREPEND_RULE   0xB27ACD49u
#define NAME_LIST_RULES     0x34D2AC21u
typedef struct { uint32_t second, third, first, fifth, fourth; } MagRule;   /* the hashes of a rule's five names */
typedef struct { uint32_t next, prev; MagRule rule; } MagRuleNode;
typedef struct { uint32_t unknown_0x00, ring; } MagRules;                   /* the ring's head: next, prev, count */
static uint32_t mag_ring(void) { return GUEST_U32(MAG_RULES_VA) + (uint32_t)offsetof(MagRules, ring); }

/* the store is asked for a name and the answer is dropped: a listing the retail build no longer prints */
static void mag_ask_name(const uint32_t *hash)
{
    const uint32_t store = guest_call(SCRIPT_TYPE_STORE_VA, 0, 0, 0, NULL), name = *hash;
    guest_thiscall(GUEST(const TypeStoreVtable, GUEST_U32(store))->name_of, store, 1, &name);
}
static void mag_list_rules(void)
{
    for (uint32_t at = GUEST_U32(mag_ring()); at != mag_ring(); at = GUEST(const MagRuleNode, at)->next) {
        const MagRule *rule = &GUEST(const MagRuleNode, at)->rule;
        mag_ask_name(&rule->first);
        mag_ask_name(&rule->second);
        mag_ask_name(&rule->third);
        mag_ask_name(&rule->fourth);
    }
}

/* the five names are all read before the first is hashed; the last may be missing */
static void mag_rule_from_script(uint32_t L, MagRule *rule)
{
    enum { RULE_NAMES = 5 };
    uint32_t name[RULE_NAMES];
    for (int i = 0; i < RULE_NAMES - 1; i++)
        name[i] = script_string(L, i + 1);
    name[RULE_NAMES - 1] = script_is_string(L, RULE_NAMES) ? script_string(L, RULE_NAMES) : 0;
    rule->second = name_hash(name[1]);
    rule->third = name_hash(name[2]);
    rule->first = name_hash(name[0]);
    rule->fourth = name_hash(name[3]);
    rule->fifth = name[4] ? name_hash(name[4]) : 0;
}

/* 0x0006B4A0: the natives of `mag`: AppendRule and PrependRule (five names), List; Load does nothing here.
 * `frame` holds the new node's address, which is not used, and the rule. */
typedef struct { uint32_t made; MagRule rule; } MagFrame;
static void mag_native(uint32_t L, uint32_t frame)
{
    const uint32_t name = script_called_name(L);
    if (name == NAME_LIST_RULES) {
        mag_list_rules();
    } else if (name == NAME_APPEND_RULE || name == NAME_PREPEND_RULE) {
        mag_rule_from_script(L, &GUEST(MagFrame, frame)->rule);
        const uint32_t ring = mag_ring();
        const uint32_t before = name == NAME_APPEND_RULE ? ring : GUEST(const MagRuleNode, ring)->next;
        const uint32_t arguments[3] = { frame + (uint32_t)offsetof(MagFrame, made), before,
                                        frame + (uint32_t)offsetof(MagFrame, rule) };
        guest_thiscall(MAG_RULE_INSERT_VA, ring, 3, arguments);
    }
}

/* the state in ecx, plain ret; 0x1C bytes of locals and four saved registers; no results */
void script_glue_mag_native(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x2Cu;
    mag_native(g_ecx, entry - 0x18u);
    g_esp = entry;
    g_eax = 0;
    guest_return(0);
}

/* ---------------------------------------------------------------- instance: layers of objects
 * A layer is given by the script as a table of entries, each a table of: the type, the behavior, how many,
 * two ranges, flags and a tag. 0x00069810 steps through an entry with the interpreter's `next`; each
 * routine here takes one more value, and leaves the key for the next step. All three words are
 * (script state, index of the entry's table, where to put it). They answer whether it was good; when it
 * was not, some leave the value on the stack (kept). */
static bool script_next(uint32_t L, int32_t table) { return script_ask(SCRIPT_NEXT_VA, L, table) != 0; }

/* what a name stands for in the store of typed data. The store's vtable is read before the name is hashed
 * and parked in the caller's second argument (`parked`), when there is one. */
static uint32_t script_typed_data(uint32_t L, uint32_t kind, uint32_t *parked)
{
    const uint32_t name = script_string(L, SCRIPT_TOP);
    const uint32_t store = guest_call(SCRIPT_TYPE_STORE_VA, 0, 0, 0, NULL);
    const uint32_t vtable = GUEST_U32(store);
    if (parked)
        *parked = vtable;
    const uint32_t wanted[2] = { kind, name_hash(name) };
    return guest_thiscall(GUEST(const TypeStoreVtable, vtable)->find, store, 2, wanted);
}

/* 0x00068FE0: the behavior: a name the store of behaviors knows */
static bool entry_take_behavior(uint32_t L, int32_t table, uint32_t *out, uint32_t *parked)
{
    if (!script_next(L, table) || !script_is_string(L, SCRIPT_TOP))
        return false;
    const uint32_t behavior = script_typed_data(L, DATA_BEHAVIOR, parked);
    *out = behavior;
    script_pop_one(L);
    return behavior != 0;
}

/* 0x00069060: how many */
static bool entry_take_count(uint32_t L, int32_t table, int32_t *out)
{
    if (!script_next(L, table) || !script_is_number(L, SCRIPT_TOP))
        return false;
    *out = script_integer(L, SCRIPT_TOP);
    script_pop_one(L);
    return true;
}

/* 0x00069100: the tag, by its name's hash: only an entry of seven values has one, else it is 0 */
static bool entry_take_tag(uint32_t L, int32_t table, uint32_t *out)
{
    enum { ENTRY_WITH_TAG = 7 };
    *out = 0;
    if (script_ask(SCRIPT_TABLE_SIZE_VA, L, table) != ENTRY_WITH_TAG || !script_next(L, table)
        || !script_is_string(L, SCRIPT_TOP))
        return false;
    *out = script_hash(L, SCRIPT_TOP);
    script_pop_one(L);
    return true;
}

/* 0x000692A0: a range: one number for both ends, or a table of two in either order. The two are read into
 * the caller's first two argument slots (`ends`, `ends_va`). */
#define ENTRY_TAKE_NUMBER_VA 0x000690B0u     /* thiscall (state, table, where): al */
typedef struct { float low, high; } ScriptRange;

static bool entry_take_range_table(uint32_t layers, uint32_t L, const float ends[2], uint32_t ends_va, ScriptRange *out)
{
    const int32_t table = script_top(L);
    bool good = false;
    if (script_ask(SCRIPT_TABLE_SIZE_VA, L, table) != 2) {
        script_pop_one(L);
        return false;
    }
    script_push_nil(L);
    const uint32_t first[3] = { L, (uint32_t)table, ends_va };
    const uint32_t second[3] = { L, (uint32_t)table, ends_va + (uint32_t)sizeof(float) };
    if ((uint8_t)guest_thiscall(ENTRY_TAKE_NUMBER_VA, layers, 3, first)
        && (uint8_t)guest_thiscall(ENTRY_TAKE_NUMBER_VA, layers, 3, second)) {
        const bool ordered = ends[0] < ends[1];
        const ScriptRange range = { ordered ? ends[0] : ends[1], ordered ? ends[1] : ends[0] };
        *out = range;
        good = true;
    }
    script_pop_one(L);
    script_pop_one(L);
    return good;
}

static bool entry_take_range(uint32_t layers, uint32_t L, int32_t table, const float ends[2], uint32_t ends_va,
                             ScriptRange *out)
{
    if (!script_next(L, table))
        return false;
    if (script_test(SCRIPT_IS_TABLE_VA, L, SCRIPT_TOP))
        return entry_take_range_table(layers, L, ends, ends_va, out);
    const bool good = script_is_number(L, SCRIPT_TOP);
    if (good)
        out->low = out->high = script_number(L, SCRIPT_TOP);
    script_pop_one(L);
    return good;
}

/* 0x000693B0: flags: a name, or a table of names, each setting or clearing bits of a starting set. A value
 * that is neither is let through, and stays on the stack (kept). */
#define FLAG_BY_NAME_VA 0x00069170u          /* thiscall (name, flags) */
#define ENTRY_FLAGS_AT_FIRST 0x10F0u
static void entry_flag_by_name(uint32_t layers, uint32_t L, uint32_t flags_va)
{
    const uint32_t arguments[2] = { script_string(L, SCRIPT_TOP), flags_va };
    guest_thiscall(FLAG_BY_NAME_VA, layers, 2, arguments);
}

static bool entry_take_flags(uint32_t layers, uint32_t L, int32_t table, uint32_t flags_va)
{
    GUEST_U32(flags_va) = ENTRY_FLAGS_AT_FIRST;
    if (!script_next(L, table))
        return false;
    if (script_test(SCRIPT_IS_TABLE_VA, L, SCRIPT_TOP)) {
        const int32_t names = script_top(L);
        script_push_nil(L);
        while (script_next(L, names)) {
            if (script_is_string(L, SCRIPT_TOP))
                entry_flag_by_name(layers, L, flags_va);
            script_pop_one(L);
        }
        script_pop_one(L);
    } else if (script_is_string(L, SCRIPT_TOP)) {
        entry_flag_by_name(layers, L, flags_va);
        script_pop_one(L);
    }
    return true;
}

/* 0x000696C0: the type: three kinds of type can be placed, and a set of variants (0x07066922) when its
 * variants are all of the first one's kind, and spawners among them count the same (0x00069590). A set
 * with no variants cannot. */
#define TYPE_SPAWNER          0xD3C99DBDu
#define TYPE_6051E88E         0x6051E88Eu
#define TYPE_D8A9DD1B         0xD8A9DD1Bu
#define TYPE_VARIANT_SET      0x07066922u
#define SPAWNER_COUNT_VA      0x00069590u    /* thiscall on the layers: (spawner) -> how many it stands for */
typedef struct { uint32_t type; uint32_t weight; } TypeVariant;
typedef struct { uint32_t count; TypeVariant variant[1]; } TypeVariants;
typedef struct { uint32_t kind; uint8_t unknown_0x04[0x6C]; uint32_t variants; } VariantSetType;   /* +0x70 */
_Static_assert(offsetof(VariantSetType, variants) == 0x70, "VariantSetType layout");

static uint32_t variant_count(uint32_t layers, uint32_t type)
{
    return GUEST_U32(type) == TYPE_SPAWNER ? guest_thiscall(SPAWNER_COUNT_VA, layers, 1, &type) : 1u;
}

static bool variants_are_alike(uint32_t layers, const VariantSetType *set)
{
    if (GUEST(const TypeVariants, set->variants)->count == 0)
        return false;
    const uint32_t first = GUEST(const TypeVariants, set->variants)->variant[0].type;
    const uint32_t kind = GUEST_U32(first), counted = variant_count(layers, first);
    uint32_t i = 0;
    while (i != GUEST(const TypeVariants, set->variants)->count) {
        const uint32_t type = GUEST(const TypeVariants, set->variants)->variant[i].type;
        if (GUEST_U32(type) != kind || variant_count(layers, type) != counted)
            break;
        i++;
    }
    return i == GUEST(const TypeVariants, set->variants)->count;
}

static bool entry_take_type(uint32_t layers, uint32_t L, int32_t table, uint32_t *out)
{
    bool good = false;
    if (!script_next(L, table) || !script_is_string(L, SCRIPT_TOP))
        return false;
    const uint32_t type = script_typed_data(L, DATA_TYPE, NULL);
    *out = type;
    if (type) {
        const uint32_t kind = GUEST_U32(type);
        good = kind == TYPE_SPAWNER || kind == TYPE_6051E88E || kind == TYPE_D8A9DD1B
            || (kind == TYPE_VARIANT_SET && variants_are_alike(layers, GUEST(const VariantSetType, type)));
    }
    script_pop_one(L);
    return good;
}

/* All six are thiscalls on the layers' object, three arguments, ret 0xC; 0x00069810 tests the low byte (of
 * the tag's, nothing). The frames are the saved registers and, for the range and the type, two locals. */
void script_glue_entry_take_behavior(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    g_eax = entry_take_behavior(GUEST_U32(entry + 4u), (int32_t)GUEST_U32(entry + 8u),
                                GUEST(uint32_t, GUEST_U32(entry + 12u)), GUEST(uint32_t, entry + 8u));
    g_esp = entry;
    guest_return(12);
}
void script_glue_entry_take_count(void)
{
    const uint32_t entry = g_esp, L = guest_arg(0), table = guest_arg(1), out = guest_arg(2);
    g_esp = entry - 4u;
    g_eax = entry_take_count(L, (int32_t)table, GUEST(int32_t, out));
    g_esp = entry;
    guest_return(12);
}
void script_glue_entry_take_tag(void)
{
    const uint32_t entry = g_esp, L = guest_arg(0), table = guest_arg(1), out = guest_arg(2);
    g_esp = entry - 12u;
    g_eax = entry_take_tag(L, (int32_t)table, GUEST(uint32_t, out));
    g_esp = entry;
    guest_return(12);
}
void script_glue_entry_take_range(void)
{
    const uint32_t entry = g_esp, L = guest_arg(0), table = guest_arg(1), out = guest_arg(2);
    g_esp = entry - 24u;
    g_eax = entry_take_range(g_ecx, L, (int32_t)table, GUEST(const float, entry + 4u), entry + 4u,
                             GUEST(ScriptRange, out));
    g_esp = entry;
    guest_return(12);
}
void script_glue_entry_take_flags(void)
{
    const uint32_t entry = g_esp, L = guest_arg(0), table = guest_arg(1), out = guest_arg(2);
    g_esp = entry - 16u;
    g_eax = entry_take_flags(g_ecx, L, (int32_t)table, out);
    g_esp = entry;
    guest_return(12);
}
void script_glue_entry_take_type(void)
{
    const uint32_t entry = g_esp, L = guest_arg(0), table = guest_arg(1), out = guest_arg(2);
    g_esp = entry - 24u;
    g_eax = entry_take_type(g_ecx, L, (int32_t)table, GUEST(uint32_t, out));
    g_esp = entry;
    guest_return(12);
}

/* ---------------------------------------------------------------- instance: what scripts hear of objects
 * instance.SetCreateFunc, SetDestroyFunc and SetCullFunc keep a script function each, for all objects and
 * for the objects of a tag. */
enum { EVENT_CREATED, EVENT_DESTROYED, EVENT_CULLED, OBJECT_EVENTS };
typedef struct { uint32_t id; int32_t function; } IdFunction;
typedef struct { uint8_t table[0x10]; } IdFunctions;         /* a slot table of IdFunction */
typedef struct {
    int32_t     for_all[OBJECT_EVENTS];      /* references, SCRIPT_NO_FUNCTION for none */
    IdFunctions by_id[OBJECT_EVENTS];        /* +0x0C */
} ObjectListeners;
_Static_assert(offsetof(ObjectListeners, by_id) == 0x0C, "ObjectListeners layout");

/* The function to call for an object: its own, else the one for all. `found_va`: where the search answers. */
static uint32_t listener_for(uint32_t listeners, uint32_t event, uint32_t id_va, uint32_t found_va)
{
    const uint32_t find[2] = { found_va, id_va };
    guest_thiscall(SCRIPT_TABLE_FIND_VA, listeners + (uint32_t)offsetof(ObjectListeners, by_id)
                   + event * (uint32_t)sizeof(IdFunctions), 2, find);
    const uint32_t found = GUEST_U32(found_va);
    return found != SCRIPT_SLOT_MISSING ? found + (uint32_t)offsetof(IdFunction, function)
                                        : listeners + event * (uint32_t)sizeof(int32_t);
}

/* 0x00069B70: tell the script of something that happened to an object: function(x, y, z, object), or
 * function(object) when the object has no place. The search leaves its answer in the second argument. */
#define PLACEMENTS_VA         0x0025B164u
#define PLACE_OF_ID_VA        0x00063ED0u    /* thiscall on the placements: (id's address) -> vec3 or 0 */
typedef struct { uint32_t id, event; } ObjectEventArguments;

static void object_event_tell(uint32_t listeners, uint32_t arguments_va)
{
    const ObjectEventArguments *arguments = GUEST(const ObjectEventArguments, arguments_va);
    const uint32_t L = world_script(), id_va = arguments_va + (uint32_t)offsetof(ObjectEventArguments, id);
    const int32_t function = GUEST(const int32_t, listener_for(listeners, arguments->event, id_va,
        arguments_va + (uint32_t)offsetof(ObjectEventArguments, event)))[0];
    if (function == SCRIPT_NO_FUNCTION)
        return;
    script_push_kept(L, function);
    const uint32_t place = guest_thiscall(PLACE_OF_ID_VA, GUEST_U32(PLACEMENTS_VA), 1, &id_va);
    if (place)
        script_push_place(L, place);
    script_push_object(L, arguments->id);
    script_run(L, place ? 4 : 1, 0);
}

/* thiscall (id, event), ret 8, three saved registers; no caller reads a result */
void script_glue_object_event_tell(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    object_event_tell(g_ecx, entry + 4u);
    g_esp = entry;
    guest_return(8);
}

/* 0x00069C30: tell the script that an object was destroyed: function(x, y, z, object, a flag, a second
 * object, by what). The last is a word for the kind of damage. */
#define DAMAGE_SOURCE_ALIVE_VA 0x00013630u   /* thiscall on a weak reference -> al */
#define STRING_COPY_VA         0x000D5280u   /* registers: to, from */
#define THING_B6B99DD3         0xB6B99DD3u
#define WORD_PHYSICAL          0x0022AFE4u
#define WORD_FIRE              0x0022B018u
#define WORD_DEATHRAY          0x0022B020u
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t kind; } DamageKind;                       /* +0x1C */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t kind;               /* +0x04  DamageKind, or 0 */
    uint8_t  unknown_0x08[0x3C];
    uint8_t  source[8];          /* +0x44  a weak reference */
    uint32_t thing;              /* +0x4C */
} ReportedDamage;
_Static_assert(offsetof(ReportedDamage, source) == 0x44, "ReportedDamage layout");
_Static_assert(offsetof(ReportedDamage, thing) == 0x4C, "ReportedDamage layout");
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t type; } DamagingThing;                    /* +0x10 */

/* fire is the death ray's when what did it is still there and is of one type */
static uint32_t damage_word_for_fire(uint32_t damage_va)
{
    const uint32_t source = damage_va + (uint32_t)offsetof(ReportedDamage, source);
    if (!(uint8_t)guest_thiscall(DAMAGE_SOURCE_ALIVE_VA, source, 0, NULL))
        return WORD_FIRE;
    const uint32_t thing = GUEST(const ReportedDamage, damage_va)->thing;
    return GUEST_U32(GUEST(const DamagingThing, thing)->type) == THING_B6B99DD3 ? WORD_DEATHRAY : WORD_FIRE;
}

static uint32_t damage_word(uint32_t damage_va)
{
    if (!damage_va || !GUEST(const ReportedDamage, damage_va)->kind)
        return WORD_PHYSICAL;
    switch (GUEST(const DamageKind, GUEST(const ReportedDamage, damage_va)->kind)->kind) {
    case 0x90162F6Cu: return 0x0022B054u;    /* quantum */
    case 0xF223D685u: return 0x0022B04Cu;    /* impact */
    case 0xFA18544Du: return 0x0022B03Cu;    /* brainextraction */
    case 0x02CB0F11u: return 0x0022B02Cu;    /* destructoray */
    case 0x31211047u: return 0x0022B00Cu;    /* sonicboom */
    case 0x5295E63Fu: return 0x0022AFFCu;    /* iondetonator */
    case 0x776DC256u: return 0x0022AFF0u;    /* zapomatic */
    case 0xEBEB1BE9u:                        /* fire, and one whose name is not known */
    case 0x4470694Eu: return damage_word_for_fire(damage_va);
    default:          return WORD_PHYSICAL;
    }
}

typedef struct { uint32_t object, place, flag, second_object, damage; } DestroyedArguments;
typedef struct { uint32_t found; char word[0x40]; } DestroyedFrame;

static void object_destroyed_tell(uint32_t listeners, uint32_t arguments_va, uint32_t frame)
{
    const DestroyedArguments *arguments = GUEST(const DestroyedArguments, arguments_va);
    const uint32_t L = world_script(), word = frame + (uint32_t)offsetof(DestroyedFrame, word);
    const uint32_t function_va = listener_for(listeners, EVENT_DESTROYED,
        arguments_va + (uint32_t)offsetof(DestroyedArguments, object), frame + (uint32_t)offsetof(DestroyedFrame, found));
    if (GUEST(const int32_t, function_va)[0] == SCRIPT_NO_FUNCTION)
        return;
    guest_call(STRING_COPY_VA, word, damage_word(arguments->damage), 0, NULL);
    script_push_kept(L, GUEST(const int32_t, function_va)[0]);
    script_push_place(L, arguments->place);
    script_push_object(L, arguments->object);
    script_ask(SCRIPT_PUSH_BOOL_VA, L, (int32_t)arguments->flag);
    script_push_object(L, arguments->second_object);
    script_push_string(L, word);
    script_run(L, 7, 0);
}

/* thiscall, five arguments, ret 0x14; 0x44 bytes of locals and three saved registers; no result is read */
void script_glue_object_destroyed_tell(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x50u;
    object_destroyed_tell(g_ecx, entry + 4u, entry - 0x44u);
    g_esp = entry;
    guest_return(20);
}

/* 0x0006A130: keep the script's function (its first argument) for an event: for every object of a tag
 * when the second names one, else for all objects. The table's address goes in the argument's place. */
#define TAGS_VA               0x00286774u
#define TAG_BY_HASH_VA        0x0010E3F0u    /* thiscall on the tags: (hash) -> the tag, or 0 */
#define TABLE_INSERT_PAIR_VA  0x00069F40u    /* thiscall on a table: (out, id's address, value's address) -> out */
typedef struct { uint32_t unknown_0x00, members; } TagVtable;            /* +0x04  () -> TagMembers */
typedef struct { int32_t count; uint32_t id[1]; } TagMembers;
typedef struct { uint32_t slot, members, made; } ListenFrame;            /* the original's locals */

static uint32_t tag_members(uint32_t tag)
{
    return guest_thiscall(GUEST(const TagVtable, GUEST_U32(tag))->members, tag, 0, NULL);
}

/* the slot of an id in a table, made (with no function) when it is not there yet */
static IdFunction *listener_slot(uint32_t table, uint32_t id_va, uint32_t frame)
{
    const uint32_t slot_va = frame + (uint32_t)offsetof(ListenFrame, slot);
    const uint32_t find[2] = { slot_va, id_va };
    guest_thiscall(SCRIPT_TABLE_FIND_VA, table, 2, find);
    if (GUEST_U32(slot_va) == SCRIPT_SLOT_MISSING) {
        const uint32_t insert[3] = { frame + (uint32_t)offsetof(ListenFrame, made), id_va, slot_va };
        GUEST_U32(slot_va) = (uint32_t)SCRIPT_NO_FUNCTION;
        GUEST_U32(slot_va) = GUEST_U32(guest_thiscall(TABLE_INSERT_PAIR_VA, table, 3, insert));
    }
    return GUEST(IdFunction, GUEST_U32(slot_va));
}

static void listener_replace(uint32_t L, int32_t *function)
{
    script_ask(SCRIPT_FORGET_VA, L, *function);
    *function = (int32_t)script_ask(SCRIPT_KEEP_FUNCTION_VA, L, 1);
}

static void object_listen(uint32_t listeners, uint32_t *event_slot, uint32_t frame)
{
    const uint32_t L = world_script();
    if (!script_is_function(L, 1))
        return;
    if (!script_is_string(L, 2)) {
        listener_replace(L, &GUEST(ObjectListeners, listeners)->for_all[*event_slot]);
        return;
    }
    const uint32_t tags = GUEST_U32(TAGS_VA), name = script_hash(L, 2);
    const uint32_t tag = guest_thiscall(TAG_BY_HASH_VA, tags, 1, &name);
    if (!tag || GUEST(const TagMembers, tag_members(tag))->count == 0)
        return;
    const uint32_t members = tag_members(tag);
    if (GUEST(const TagMembers, members)->count <= 0)
        return;
    *event_slot = listeners + (uint32_t)offsetof(ObjectListeners, by_id) + *event_slot * (uint32_t)sizeof(IdFunctions);
    for (int32_t i = 0; i < GUEST(const TagMembers, members)->count; i++) {
        const uint32_t id_va = members + (uint32_t)offsetof(TagMembers, id) + (uint32_t)i * (uint32_t)sizeof(uint32_t);
        listener_replace(L, &listener_slot(*event_slot, id_va, frame)->function);
    }
}

/* thiscall (event), ret 4; three locals and up to four saved registers; no caller reads a result */
void script_glue_object_listen(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 28u;
    object_listen(g_ecx, GUEST(uint32_t, entry + 4u), entry - 12u);
    g_esp = entry;
    guest_return(4);
}

/* ---------------------------------------------------------------- mission objectives
 * An objective is a native object with a script table of its own, whose Start, Stop and other functions it
 * calls. Its classes take properties from the script by name: (name's hash, index of the value) -> 0, or
 * -1 for a name nobody knows; what a class does not know goes to the base's (0x0006DCB0). */
#define OBJECTIVE_BASE_VTABLE   0x0022B894u
#define OBJECTIVE_BASE_SET_VA   0x0006DCB0u
typedef struct { uint32_t word[17]; } ObjectiveRecord;
typedef struct {
    uint32_t vtable;             /* +0x00  slot 0: (name's hash, index of the first argument) -> results or -1 */
    ObjectiveRecord record;      /* +0x04 */
    uint32_t unknown_0x48;       /* 0; 0x0006DF10 and 0x0006DF50 set 1 to 3 when it starts and stops */
    int32_t  table;              /* +0x4C  the reference to its script table */
    uint32_t script;             /* +0x50 */
    float    unknown_0x54;       /* +0x54  1.0; the number a script sets (0x0006DCB0) */
    uint32_t unknown_0x58;       /* 0 */
} Objective;
_Static_assert(offsetof(Objective, unknown_0x48) == 0x48, "Objective layout");
_Static_assert(sizeof(Objective) == 0x5C, "Objective size");

/* 0x0006DC10: the base's constructor: the record is copied and the table at `index` kept. */
static void objective_init(Objective *objective, uint32_t L, const ObjectiveRecord *record, int32_t index)
{
    objective->vtable = OBJECTIVE_BASE_VTABLE;
    objective->record = *record;
    objective->unknown_0x48 = 0;
    objective->unknown_0x58 = 0;
    objective->script = L;
    objective->unknown_0x54 = 1.0f;
    script_ask(SCRIPT_PUSH_COPY_VA, L, index);
    objective->table = (int32_t)script_ask(SCRIPT_KEEP_TOP_VA, L, SCRIPT_KEEP_LOCKED);
}

/* thiscall (state, record, index), ret 0xC, three saved registers; the result is the object, as in every
 * constructor, though the thirteen that call it do not read it */
void script_glue_objective_init(void)
{
    const uint32_t entry = g_esp, self = g_ecx, L = guest_arg(0), record = guest_arg(1), index = guest_arg(2);
    g_esp = entry - 12u;
    objective_init(GUEST(Objective, self), L, GUEST(const ObjectiveRecord, record), (int32_t)index);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}

/* 0x0006DD60: call one of an objective's functions by name, with the values from `first` to the top as
 * arguments. A native method of that name comes first; else the script table's, called with the table and
 * the arguments while the objective is on the list of those running. How many results are on the stack. */
#define OBJECTIVES_RUNNING_VA   0x00248888u  /* a ring: next, prev; how many */
typedef struct { uint32_t next, prev, objective; } RunningNode;
typedef struct { uint32_t next, prev, unknown_0x08; int32_t count; } RunningRing;
_Static_assert(offsetof(RunningRing, count) == 0x0C, "RunningRing layout");

/* with no memory the ring is given a null node (kept) */
static void objective_running_push(uint32_t objective)
{
    static const uint32_t bytes = (uint32_t)sizeof(RunningNode);
    RunningRing *ring = GUEST(RunningRing, OBJECTIVES_RUNNING_VA);
    const uint32_t last = ring->prev;
    const uint32_t node = guest_thiscall(SCRIPT_ALLOC_VA, 0, 1, &bytes);
    if (node)
        *GUEST(RunningNode, node) = (RunningNode){ OBJECTIVES_RUNNING_VA, last, objective };
    ring->prev = node;
    GUEST(RunningNode, last)->next = node;
    ring->count++;
}
static void objective_running_pop(void)
{
    RunningRing *ring = GUEST(RunningRing, OBJECTIVES_RUNNING_VA);
    const uint32_t node_va = ring->prev;
    RunningNode *node = GUEST(RunningNode, node_va);
    const uint32_t next = node->next, prev = node->prev;
    GUEST(RunningNode, prev)->next = next;
    GUEST(RunningNode, next)->prev = prev;
    node->next = 0;
    node->prev = 0;
    guest_thiscall(SCRIPT_FREE_VA, 0, 1, &node_va);
    ring->count--;
}

/* `first_slot` is the second argument's place: it is reused for where the results begin */
static int32_t objective_call(uint32_t self, uint32_t name, int32_t *first_slot)
{
    const Objective *objective = GUEST(const Objective, self);
    const uint32_t vtable = objective->vtable;
    const int32_t first = *first_slot;
    const uint32_t native[2] = { name_hash(name), (uint32_t)first };
    const int32_t answered = (int32_t)guest_thiscall(GUEST_U32(vtable), self, 2, native);
    if (answered >= 0)
        return answered;

    const int32_t arguments = script_top(objective->script) + (1 - first);
    script_push_kept(objective->script, objective->table);
    *first_slot = script_top(objective->script);
    script_push_named(objective->script, script_top(objective->script), name);
    if (script_is_function(objective->script, script_top(objective->script))) {
        script_push_kept(objective->script, objective->table);
        for (int32_t i = 0; i < arguments; i++)
            script_ask(SCRIPT_PUSH_COPY_VA, objective->script, i + first);
        objective_running_push(self);
        script_run(objective->script, arguments + 1, SCRIPT_ALL_RESULTS);
        objective_running_pop();
    } else {
        script_pop_one(objective->script);
    }
    const int32_t top = script_top(objective->script), table = *first_slot;
    script_ask(SCRIPT_REMOVE_VA, objective->script, table);
    return top - table;
}

/* thiscall (name, first argument, a third that is not used), ret 0xC; four saved registers; 0x0006DEA0
 * and the natives of `mission` read the result */
void script_glue_objective_call(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 16u;
    g_eax = (uint32_t)objective_call(g_ecx, name, GUEST(int32_t, entry + 8u));
    g_esp = entry;
    guest_return(12);
}

static int32_t objective_base_set(uint32_t self, uint32_t name, int32_t index)
{
    const uint32_t arguments[2] = { name, (uint32_t)index };
    return (int32_t)guest_thiscall(OBJECTIVE_BASE_SET_VA, self, 2, arguments);
}

/* 0x0006F2F0: property SetMode: the mode's name (at most 63 letters) and its hash. */
#define PROPERTY_SET_MODE  0xC7C383A3u
#define STRING_COPY_MOST_VA 0x000D52A0u      /* registers: to, from; (size) */
enum { OBJECTIVE_MODE_SIZE = 0x40 };
typedef struct { Objective base; char mode[OBJECTIVE_MODE_SIZE]; uint32_t mode_hash; } ModeObjective;
_Static_assert(offsetof(ModeObjective, mode_hash) == 0x9C, "ModeObjective layout");

static int32_t objective_set_mode(uint32_t self, uint32_t name, int32_t index)
{
    static const uint32_t size = OBJECTIVE_MODE_SIZE;
    if (name != PROPERTY_SET_MODE)
        return objective_base_set(self, name, index);
    const uint32_t mode = self + (uint32_t)offsetof(ModeObjective, mode);
    guest_call(STRING_COPY_MOST_VA, mode, script_string(GUEST(const Objective, self)->script, index), 1, &size);
    GUEST(ModeObjective, self)->mode_hash = name_hash(mode);
    return 0;
}

/* 0x0006F5E0: property SetTag: the hash of the tag's name. */
#define PROPERTY_SET_TAG   0x6CFE93CCu
typedef struct { Objective base; uint32_t tag; } TagObjective;                                  /* +0x5C */
_Static_assert(offsetof(TagObjective, tag) == 0x5C, "TagObjective layout");

static int32_t objective_set_tag(uint32_t self, uint32_t name, int32_t index)
{
    if (name != PROPERTY_SET_TAG)
        return objective_base_set(self, name, index);
    GUEST(TagObjective, self)->tag = script_hash(GUEST(const Objective, self)->script, index);
    return 0;
}

/* 0x0006F870 (vtable 0x0022BA34, slot 12): an objective about a tag and up to eight regions. */
#define PROPERTY_SET_TEST       0x776AB225u
#define PROPERTY_SET_REGION     0x0094C97Au
#define PROPERTY_SET_CHECK      0xBDDC88F4u
#define PROPERTY_SET_REGIONS    0xCD1893CBu  /* SetSequentialRegions */
#define CHECK_OUT               0x1B525A45u
#define CHECK_IN                0x56D725FBu
#define TEST_CLASSIFY_VA        0x0006E240u  /* thiscall on the test: (name) */
#define FORMAT_NUMBER_VA        0x000D5410u  /* cdecl (to, size, format, number) */
#define FORMAT_DECIMAL          0x0022B984u  /* "%d" */
enum { OBJECTIVE_REGIONS = 8, REGION_NUMBER_SIZE = 0x10 };
typedef struct {
    Objective base;
    uint32_t tag;                /* +0x5C */
    uint32_t unknown_0x60;
    uint32_t check_out;          /* +0x64  1: outside of the regions, 0: inside */
    uint32_t region[OBJECTIVE_REGIONS];      /* +0x68 */
    int32_t  regions;            /* +0x88 */
    int32_t  test_number;        /* +0x8C  the test: a number, and the kind 0x0006E240 finds in its name */
} RegionObjective;
_Static_assert(offsetof(RegionObjective, region) == 0x68, "RegionObjective layout");
_Static_assert(offsetof(RegionObjective, test_number) == 0x8C, "RegionObjective layout");

static uint32_t region_by_id(uint32_t resources, uint32_t id)
{
    return guest_thiscall(SCRIPT_REGION_BY_ID_VA, resources, 1, &id);
}
static void objective_regions_clear(RegionObjective *objective)
{
    for (int i = 0; i < OBJECTIVE_REGIONS; i++)
        objective->region[i] = 0;
    objective->regions = 0;
}
static void objective_set_region(RegionObjective *objective, int32_t index)
{
    objective_regions_clear(objective);
    const uint32_t name = script_string(objective->base.script, index), resources = GUEST_U32(SCRIPT_RESOURCES_VA);
    objective->region[0] = region_by_id(resources, name_hash(name));
    if (objective->region[0])
        objective->regions = 1;
}

/* The regions `name`, `name1`, `name2` ... `name7`, up to the first that is not there. The hash of the bare
 * name stays in the index's place; a number's text is made at `number_va` and hashed on from it. */
static void objective_set_regions(RegionObjective *objective, int32_t *index_slot, uint32_t number_va)
{
    objective_regions_clear(objective);
    const uint32_t id = script_hash(objective->base.script, *index_slot);
    *index_slot = (int32_t)id;
    const uint32_t bare = region_by_id(GUEST_U32(SCRIPT_RESOURCES_VA), id);
    if (!bare)
        return;
    objective->region[0] = bare;
    objective->regions = 1;
    for (uint32_t i = 1; i < OBJECTIVE_REGIONS; i++) {
        const uint32_t format[4] = { number_va, REGION_NUMBER_SIZE, FORMAT_DECIMAL, i };
        *GUEST(char, number_va) = '\0';
        guest_thiscall(FORMAT_NUMBER_VA, 0, 4, format);
        const uint32_t numbered = guest_call(SCRIPT_NAME_HASH_VA, number_va, id, 0, NULL);
        const uint32_t region = region_by_id(GUEST_U32(SCRIPT_RESOURCES_VA), numbered);
        if (!region)
            return;
        objective->regions++;
        objective->region[i] = region;
    }
}

static int32_t region_objective_set(uint32_t self, uint32_t name, int32_t *index_slot, uint32_t number_va)
{
    RegionObjective *objective = GUEST(RegionObjective, self);
    const int32_t index = *index_slot;
    switch (name) {
    case PROPERTY_SET_TEST: {
        const uint32_t test = script_string(objective->base.script, index);
        guest_thiscall(TEST_CLASSIFY_VA, self + (uint32_t)offsetof(RegionObjective, test_number), 1, &test);
        objective->test_number = script_integer(objective->base.script, index + 1);
        return 0;
    }
    case PROPERTY_SET_REGION:
        objective_set_region(objective, index);
        return 0;
    case PROPERTY_SET_CHECK: {
        const uint32_t check = script_hash(objective->base.script, index);
        if (check == CHECK_OUT || check == CHECK_IN)
            objective->check_out = check == CHECK_OUT;
        return 0;
    }
    case PROPERTY_SET_TAG:
        objective->tag = script_hash(objective->base.script, index);
        return 0;
    case PROPERTY_SET_REGIONS:
        objective_set_regions(objective, index_slot, number_va);
        return 0;
    default:
        return objective_base_set(self, name, index);
    }
}

/* 0x00070610 (vtable 0x0022BAD4): properties SetDelay and SetNotify. */
#define PROPERTY_SET_DELAY   0xF5315BF6u
#define PROPERTY_SET_NOTIFY  0x4DA20347u
typedef struct { Objective base; uint32_t unknown_0x5C; float delay; uint8_t notify; } DelayObjective;
_Static_assert(offsetof(DelayObjective, delay) == 0x60, "DelayObjective layout");
_Static_assert(offsetof(DelayObjective, notify) == 0x64, "DelayObjective layout");

static int32_t delay_objective_set(uint32_t self, uint32_t name, int32_t index)
{
    DelayObjective *objective = GUEST(DelayObjective, self);
    if (name == PROPERTY_SET_DELAY)
        objective->delay = script_number(objective->base.script, index);
    else if (name == PROPERTY_SET_NOTIFY)
        objective->notify = !script_is_nil(objective->base.script, index);
    else
        return objective_base_set(self, name, index);
    return 0;
}

/* all four: thiscall (name's hash, index), ret 8; the result is 0 or the base's; one saved register, and
 * for the regions 0x10 bytes of locals and up to four */
void script_glue_objective_set_mode(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0), index = guest_arg(1);
    g_esp = entry - 4u;
    g_eax = (uint32_t)objective_set_mode(g_ecx, name, (int32_t)index);
    g_esp = entry;
    guest_return(8);
}
void script_glue_objective_set_tag(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0), index = guest_arg(1);
    g_esp = entry - 4u;
    g_eax = (uint32_t)objective_set_tag(g_ecx, name, (int32_t)index);
    g_esp = entry;
    guest_return(8);
}
void script_glue_region_objective_set(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 0x20u;
    g_eax = (uint32_t)region_objective_set(g_ecx, name, GUEST(int32_t, entry + 8u), entry - 0x10u);
    g_esp = entry;
    guest_return(8);
}
void script_glue_delay_objective_set(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0), index = guest_arg(1);
    g_esp = entry - 4u;
    g_eax = (uint32_t)delay_objective_set(g_ecx, name, (int32_t)index);
    g_esp = entry;
    guest_return(8);
}

/* 0x0006E3A0, 0x0006F3F0: the constructors of two classes of objective whose record ends in a mode's name and hash
 * (ModeObjective): the class between (0x0006F2B0) does the rest, then their own words are set. */
#define MODE_OBJECTIVE_INIT_VA    0x0006F2B0u  /* thiscall (state, record, index, mode record *) */
#define OBJECTIVE_22B954_VTABLE   0x0022B954u
#define OBJECTIVE_22BA0C_VTABLE   0x0022BA0Cu
typedef struct { ModeObjective base; uint32_t unknown_0xA0; int32_t unknown_0xA4; uint32_t unknown_0xA8, unknown_0xAC; } Objective22B954;
typedef struct { ModeObjective base; uint32_t unknown_0xA0, unknown_0xA4, unknown_0xA8, unknown_0xAC, unknown_0xB0; } Objective22BA0C;
_Static_assert(offsetof(Objective22B954, unknown_0xA0) == 0xA0, "Objective22B954 layout");
_Static_assert(sizeof(Objective22BA0C) == 0xB4, "Objective22BA0C layout");

static void objective_22b954_construct(uint32_t self, const uint32_t arguments[4])
{
    Objective22B954 *objective = GUEST(Objective22B954, self);
    guest_thiscall(MODE_OBJECTIVE_INIT_VA, self, 4, arguments);
    objective->unknown_0xA0 = 0;
    objective->base.base.vtable = OBJECTIVE_22B954_VTABLE;
    objective->unknown_0xA4 = -1;
    objective->unknown_0xA8 = 0;
    objective->unknown_0xAC = 0;
}

static void objective_22ba0c_construct(uint32_t self, const uint32_t arguments[4])
{
    Objective22BA0C *objective = GUEST(Objective22BA0C, self);
    guest_thiscall(MODE_OBJECTIVE_INIT_VA, self, 4, arguments);
    objective->unknown_0xA0 = 0;
    objective->base.base.vtable = OBJECTIVE_22BA0C_VTABLE;
    objective->unknown_0xA4 = 0;
    objective->unknown_0xA8 = 0;
    objective->unknown_0xAC = 0;
    objective->unknown_0xB0 = 0;
}

/* both: thiscall, four arguments, ret 0x10, one saved register; the result is the object */
void script_glue_objective_22b954_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t arguments[4] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3) };
    g_esp = entry - 4u;
    objective_22b954_construct(self, arguments);
    g_esp = entry;
    g_eax = self;
    guest_return(16);
}
void script_glue_objective_22ba0c_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t arguments[4] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3) };
    g_esp = entry - 4u;
    objective_22ba0c_construct(self, arguments);
    g_esp = entry;
    g_eax = self;
    guest_return(16);
}

/* ---- an objective's step ----
 * Slot 4 of its class: is it done? Each class has its own way of finding out; two of them also tell the script
 * ("Changed", with two values) when what they watch changes. */
#define OBJECTIVE_CALL_VA         0x0006DEA0u  /* thiscall (name, not used, arguments, results wanted): 0x0006DD60, then
                                                * the results are cut or filled up to as many as wanted */
#define NAME_PROCESS_VA           0x0022B904u
#define NAME_CHANGED_VA           0x0022A958u
#define NAME_INIT_VA              0x0022BAFCu
enum { OBJECTIVE_RUNS = 1, OBJECTIVE_IS_DONE = 2 };

static void objective_ask(uint32_t self, uint32_t name, uint32_t unused, int32_t arguments, int32_t results)
{
    const uint32_t words[4] = { name, unused, (uint32_t)arguments, (uint32_t)results };
    guest_thiscall(OBJECTIVE_CALL_VA, self, 4, words);
}

/* 0x0006E0A0 (vtable 0x0022B8EC): done when the script's Process answers anything but nil. */
static uint32_t objective_step_by_script(uint32_t self)
{
    const Objective *objective = GUEST(const Objective, self);
    objective_ask(self, NAME_PROCESS_VA, 0, 0, 1);
    const uint32_t answer = script_is_nil(objective->script, SCRIPT_TOP) ? OBJECTIVE_RUNS : OBJECTIVE_IS_DONE;
    script_pop_one(objective->script);
    return answer;
}

/* 0x000706A0 (vtable 0x0022BAD4): done when its delay is over. With notify set, the script is told at every step how
 * much is left (never below 0) and how much is over. */
typedef struct { uint8_t unknown_0x00[0x0C]; float clock; } ScriptClock;                       /* +0x0C */
typedef struct { Objective base; float since; float delay; uint8_t notify; } TimedObjective;    /* DelayObjective, its +0x5C named */
_Static_assert(offsetof(TimedObjective, since) == 0x5C, "TimedObjective layout");
_Static_assert(offsetof(TimedObjective, notify) == 0x64, "TimedObjective layout");

static void script_push_float(uint32_t L, float value)
{
    uint32_t word;
    memcpy(&word, &value, sizeof word);
    guest_thiscall(SCRIPT_PUSH_FLOAT_VA, L, 1, &word);
}

static uint32_t objective_step_by_delay(uint32_t self)
{
    const TimedObjective *objective = GUEST(const TimedObjective, self);
    const float nothing = *GUEST(const float, GAME_FLOAT_0_VA);
    const double over = x87_sub(GUEST(const ScriptClock, GUEST_U32(SCRIPT_WORLD_VA))->clock, objective->since);
    const double left = x87_sub(objective->delay, over);
    const float shown = nothing < left ? (float)left : 0.0f;
    if (objective->notify) {
        script_push_float(objective->base.script, shown);
        script_push_float(objective->base.script, (float)over);
        objective_ask(self, NAME_CHANGED_VA, 1, 2, 0);
        script_ask(SCRIPT_POP_VA, objective->base.script, 2);
    }
    return shown > nothing ? OBJECTIVE_RUNS : OBJECTIVE_IS_DONE;
}

/* The things a tag names: what the table of tags has for it is asked for its list. */
#define TAG_TABLE_VA              0x00286774u  /* holds the table */
#define TAG_TABLE_GET_VA          0x0010E3F0u  /* thiscall (tag) -> its entry, or 0: hash_get_value */
typedef struct { uint8_t unknown_0x00[4]; uint32_t list; } TagEntryVtable;                     /* +0x04  () -> TaggedList *, or 0 */
typedef struct { int32_t count; uint32_t key[1]; } TaggedList;                                 /* as many as it counts */

static uint32_t tagged_list(uint32_t tag)
{
    const uint32_t entry = tag ? guest_thiscall(TAG_TABLE_GET_VA, GUEST_U32(TAG_TABLE_VA), 1, &tag) : 0;
    return entry ? guest_thiscall(GUEST(const TagEntryVtable, GUEST_U32(entry))->list, entry, 0, NULL) : 0;
}

/* when the count is not what it was, the script's Changed hears it, and how many there are in all */
typedef struct { Objective base; uint32_t tag; int32_t counted; } CountingObjective;            /* +0x5C, +0x60 */
_Static_assert(offsetof(CountingObjective, counted) == 0x60, "CountingObjective layout");

static void counting_objective_tell(uint32_t self, int32_t counted, int32_t all)
{
    CountingObjective *objective = GUEST(CountingObjective, self);
    if (objective->counted == counted)
        return;
    objective->counted = counted;
    script_push_integer(objective->base.script, counted);
    script_push_integer(objective->base.script, all);
    objective_ask(self, NAME_CHANGED_VA, 0, 2, 0);
    script_ask(SCRIPT_POP_VA, objective->base.script, 2);
}

/* 0x0006FE20 (vtable 0x0022BA34): done when all that its tag names are gone; a building counts as gone once it falls. */
#define KEYED_GONE_TABLE_VA       0x0025B164u  /* holds what keyed_object_is_gone asks */
#define KEYED_IS_GONE_VA          0x00063E60u  /* thiscall (key *); al: keyed_object_is_gone */
#define KEYED_OBJECT_VA           0x00074000u  /* the key in ecx -> the object, or 0: live_object_by_key */
#define CLASS_BUILDING            0xAB958B2Cu  /* "building" */
#define BUILDING_FALLING          0x02670AF1u  /* "falling" */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t is_a; } KindVtable;                      /* +0x1C  (class); al */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0xD0]; uint32_t state; } TaggedBuilding; /* +0xD4  where its state's name is */
_Static_assert(offsetof(TaggedBuilding, state) == 0xD4, "TaggedBuilding layout");

static bool tagged_is_gone(uint32_t key_va)
{
    static const uint32_t building = CLASS_BUILDING;
    if (guest_thiscall(KEYED_IS_GONE_VA, GUEST_U32(KEYED_GONE_TABLE_VA), 1, &key_va) & 0xFFu)
        return true;
    const uint32_t object = guest_thiscall(KEYED_OBJECT_VA, GUEST_U32(key_va), 0, NULL);
    if (!object || !(guest_thiscall(GUEST(const KindVtable, GUEST_U32(object))->is_a, object, 1, &building) & 0xFFu))
        return false;
    const uint32_t state = GUEST(const TaggedBuilding, object)->state;
    return state && GUEST_U32(state) == BUILDING_FALLING;
}

static uint32_t objective_step_by_gone(uint32_t self)
{
    const uint32_t list_va = tagged_list(GUEST(const CountingObjective, self)->tag);
    const TaggedList *list = GUEST(const TaggedList, list_va);
    int32_t gone = 0;
    if (!list_va)
        return OBJECTIVE_RUNS;
    for (int32_t i = 0; i != list->count; i++)
        if (tagged_is_gone(list_va + (uint32_t)offsetof(TaggedList, key) + (uint32_t)i * (uint32_t)sizeof(uint32_t)))
            gone++;
    counting_objective_tell(self, gone, list->count);
    return gone == list->count ? OBJECTIVE_IS_DONE : OBJECTIVE_RUNS;
}

/* 0x0006FF20 (vtable 0x0022BA64): done when as many as its test wants of what its tag names are in (or out of) its
 * regions. The count is kept in the frame, where the test reads it. */
#define KEYED_POSITION_VA         0x00074030u  /* the key in ecx -> where it is, or 0: position_by_key */
#define REGIONS_ACCEPT_VA         0x0006F690u  /* thiscall (place); al: area_filter_accepts */
#define TEST_HOLDS_VA             0x0006E2F0u  /* thiscall on the test (int32 *); al: stored_compare */

static uint32_t objective_step_by_regions(uint32_t self, uint32_t count_va)
{
    const RegionObjective *objective = GUEST(const RegionObjective, self);
    int32_t inside = 0;
    GUEST_U32(count_va) = 0;
    const uint32_t list_va = objective->regions ? tagged_list(objective->tag) : 0;
    const TaggedList *list = GUEST(const TaggedList, list_va);
    if (!list_va)
        return OBJECTIVE_RUNS;
    for (int32_t i = 0; i != list->count; i++) {
        const uint32_t place = guest_thiscall(KEYED_POSITION_VA, list->key[i], 0, NULL);
        if (place && (guest_thiscall(REGIONS_ACCEPT_VA, self, 1, &place) & 0xFFu))
            inside++;
    }
    GUEST_U32(count_va) = (uint32_t)inside;
    counting_objective_tell(self, inside, list->count);
    const uint32_t test = self + (uint32_t)offsetof(RegionObjective, test_number);
    return guest_thiscall(TEST_HOLDS_VA, test, 1, &count_va) & 0xFFu ? OBJECTIVE_IS_DONE : OBJECTIVE_RUNS;
}

/* all four: thiscall, no arguments, plain ret; the result is the answer */
void script_glue_objective_step_by_script(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = objective_step_by_script(g_ecx);
    g_esp = entry;
    guest_return(0);
}
void script_glue_objective_step_by_delay(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    g_eax = objective_step_by_delay(g_ecx);
    g_esp = entry;
    guest_return(0);
}
void script_glue_objective_step_by_gone(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;
    g_eax = objective_step_by_gone(g_ecx);
    g_esp = entry;
    guest_return(0);
}
void script_glue_objective_step_by_regions(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;
    g_eax = objective_step_by_regions(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x000707C0, 0x000707E0: start or stop one objective of a mission; the natives of `mission` call these. */
#define OBJECTIVE_START_VA        0x0006DF10u  /* thiscall (first argument) */
#define OBJECTIVE_STOP_VA         0x0006DF50u  /* thiscall (first argument, done) */
static void objective_start(uint32_t objective, uint32_t first) { guest_thiscall(OBJECTIVE_START_VA, objective, 1, &first); }
static void objective_stop(uint32_t objective, uint32_t first, uint32_t done)
{
    const uint32_t arguments[2] = { first, done };
    guest_thiscall(OBJECTIVE_STOP_VA, objective, 2, arguments);
}

/* stdcall (objective, first argument), ret 8, and (objective, first argument, done), ret 0xC; no caller reads a result */
void script_glue_objective_start(void)
{
    objective_start(guest_arg(0), guest_arg(1));
    guest_return(8);
}
void script_glue_objective_stop(void)
{
    objective_stop(guest_arg(0), guest_arg(1), guest_arg(2));
    guest_return(12);
}

/* 0x0006F500 (vtable 0x0022BA0C, over the one with a mode): property SetTest: two tests of the same kind, the
 * number of the first a float and that of the second whole; and a property (0x453E25CC, its name is not known)
 * that says which of the player's forms the objective is about. */
#define PROPERTY_SET_FORM  0x453E25CCu
#define FORM_NAME_ACTIVE   0x65E86346u       /* "active" */
#define FORM_NAME_UFO      0x0E4C7BD2u       /* "ufo" */
#define FORM_NAME_ALIEN    0x6E7886A9u       /* "alien" */
enum { FORM_ACTIVE = 0, FORM_ALIEN = 1, FORM_UFO = 2 };
typedef struct { float number; uint32_t kind; } FloatTest;
typedef struct { int32_t number; uint32_t kind; } IntegerTest;
typedef struct {
    ModeObjective base;
    uint32_t      form;          /* +0xA0 */
    FloatTest     first;         /* +0xA4 */
    IntegerTest   second;        /* +0xAC */
} TwoTestObjective;
_Static_assert(offsetof(TwoTestObjective, form) == 0xA0, "TwoTestObjective layout");
_Static_assert(offsetof(TwoTestObjective, second) == 0xAC, "TwoTestObjective layout");

static void objective_set_two_tests(uint32_t self, int32_t index)
{
    TwoTestObjective *objective = GUEST(TwoTestObjective, self);
    const Objective *base = &objective->base.base;
    const uint32_t first_name = script_string(base->script, index);
    guest_thiscall(TEST_CLASSIFY_VA, self + (uint32_t)offsetof(TwoTestObjective, first), 1, &first_name);
    const uint32_t second_name = script_string(base->script, index);
    guest_thiscall(TEST_CLASSIFY_VA, self + (uint32_t)offsetof(TwoTestObjective, second), 1, &second_name);
    objective->first.number = script_number(base->script, index + 1);
    objective->second.number = script_integer(base->script, index + 1);
}
static void objective_set_form(uint32_t self, int32_t index)
{
    TwoTestObjective *objective = GUEST(TwoTestObjective, self);
    switch (script_hash(objective->base.base.script, index)) {
    case FORM_NAME_ALIEN:  objective->form = FORM_ALIEN; break;
    case FORM_NAME_ACTIVE: objective->form = FORM_ACTIVE; break;
    case FORM_NAME_UFO:    objective->form = FORM_UFO; break;
    default: break;
    }
}
#define MODE_OBJECTIVE_SET_VA 0x0006F2F0u    /* thiscall (name, index): objective_set_mode */

static int32_t two_test_objective_set(uint32_t self, uint32_t name, int32_t index)
{
    const uint32_t arguments[2] = { name, (uint32_t)index };
    if (name == PROPERTY_SET_TEST)
        objective_set_two_tests(self, index);
    else if (name == PROPERTY_SET_FORM)
        objective_set_form(self, index);
    else
        return (int32_t)guest_thiscall(MODE_OBJECTIVE_SET_VA, self, 2, arguments);
    return 0;
}

/* thiscall (name's hash, index), ret 8; 0 or what the class below answers; one saved register, for the tests four */
void script_glue_two_test_objective_set(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0), index = guest_arg(1);
    g_esp = entry - 16u;
    g_eax = (uint32_t)two_test_objective_set(g_ecx, name, (int32_t)index);
    g_esp = entry;
    guest_return(8);
}

/* 0x0006F650, 0x0006F800, 0x000705E0: the constructors of the objectives about a tag, about regions and about a
 * delay: the base's, then nothing chosen yet. */
#define OBJECTIVE_INIT_VA        0x0006DC10u /* thiscall (state, record, index): objective_init */
#define TAG_OBJECTIVE_VTABLE     0x0022BA34u
#define REGION_OBJECTIVE_VTABLE  0x0022BA64u
#define DELAY_OBJECTIVE_VTABLE   0x0022BAD4u
#define OBJECTIVE_NONE_0x60      0xFFFFFFFFu /* what the word at +0x60 starts with; its use is not known */
typedef struct { TagObjective base; uint32_t unknown_0x60; } TagObjectiveWhole;
typedef struct { RegionObjective base; uint32_t test_kind; } RegionObjectiveWhole;               /* +0x90 */
_Static_assert(sizeof(TagObjectiveWhole) == 0x64, "TagObjectiveWhole size");
_Static_assert(offsetof(RegionObjectiveWhole, test_kind) == 0x90, "RegionObjectiveWhole layout");

static uint32_t tag_objective_construct(uint32_t self, const uint32_t arguments[3])
{
    TagObjectiveWhole *objective = GUEST(TagObjectiveWhole, self);
    guest_thiscall(OBJECTIVE_INIT_VA, self, 3, arguments);
    objective->base.tag = 0;
    objective->unknown_0x60 = OBJECTIVE_NONE_0x60;
    objective->base.base.vtable = TAG_OBJECTIVE_VTABLE;
    return self;
}
static uint32_t region_objective_construct(uint32_t self, const uint32_t arguments[3])
{
    RegionObjectiveWhole *objective = GUEST(RegionObjectiveWhole, self);
    guest_thiscall(OBJECTIVE_INIT_VA, self, 3, arguments);
    objective->base.tag = 0;
    objective->base.check_out = 0;
    objective->base.unknown_0x60 = OBJECTIVE_NONE_0x60;
    objective->base.base.vtable = REGION_OBJECTIVE_VTABLE;
    objective->base.test_number = 0;
    objective->test_kind = 0;
    objective_regions_clear(&objective->base);
    return self;
}
static uint32_t delay_objective_construct(uint32_t self, const uint32_t arguments[3])
{
    DelayObjective *objective = GUEST(DelayObjective, self);
    guest_thiscall(OBJECTIVE_INIT_VA, self, 3, arguments);
    objective->unknown_0x5C = 0;
    objective->delay = 0.0f;
    objective->notify = 0;
    objective->base.vtable = DELAY_OBJECTIVE_VTABLE;
    return self;
}

/* all three: thiscall (state, record, index), ret 0xC, one saved register; the object */
void script_glue_tag_objective_construct(void)
{
    const uint32_t entry = g_esp, arguments[3] = { guest_arg(0), guest_arg(1), guest_arg(2) };
    g_esp = entry - 4u;
    g_eax = tag_objective_construct(g_ecx, arguments);
    g_esp = entry;
    guest_return(12);
}
void script_glue_region_objective_construct(void)
{
    const uint32_t entry = g_esp, arguments[3] = { guest_arg(0), guest_arg(1), guest_arg(2) };
    g_esp = entry - 4u;
    g_eax = region_objective_construct(g_ecx, arguments);
    g_esp = entry;
    guest_return(12);
}
void script_glue_delay_objective_construct(void)
{
    const uint32_t entry = g_esp, arguments[3] = { guest_arg(0), guest_arg(1), guest_arg(2) };
    g_esp = entry - 4u;
    g_eax = delay_objective_construct(g_ecx, arguments);
    g_esp = entry;
    guest_return(12);
}

/* 0x00089360: the natives of the power-ups' library: Add(type, x, y, z), GetNum(), RemoveAll() and
 * SetPowerupEventFunc(function). */
#define POWERUPS_VA                0x0025FD00u   /* -> the object that keeps the power-ups */
#define POWERUP_ADD_VA             0x000891F0u   /* registers: the type's hash, a vec3's address */
#define POWERUPS_REMOVE_ALL_VA     0x00089050u   /* thiscall on the power-ups () */
#define POWERUPS_SET_FUNCTION_VA   0x00089020u   /* thiscall on the power-ups (index) */
#define NAME_POWERUP_GET_NUM       0xDC1EF531u
#define NAME_POWERUP_ADD           0x9F1D54D0u
#define NAME_POWERUP_REMOVE_ALL    0xA172908Fu
#define NAME_POWERUP_SET_FUNCTION  0x4DDC5582u
typedef struct { uint32_t unknown_0x00; int32_t count; } PowerupList;     /* +0x04 */

static int32_t powerup_natives(uint32_t L, uint32_t place_va)
{
    const uint32_t powerups = GUEST_U32(POWERUPS_VA);
    switch (script_called_name(L)) {
    case NAME_POWERUP_ADD: {
        const uint32_t type = script_hash(L, 1);
        float *place = GUEST(float, place_va);
        for (int axis = 0; axis < 3; axis++)
            place[axis] = script_number(L, axis + 2);
        guest_call(POWERUP_ADD_VA, type, place_va, 0, NULL);
        return 0;
    }
    case NAME_POWERUP_SET_FUNCTION:
        script_ask(POWERUPS_SET_FUNCTION_VA, powerups, 1);
        return 0;
    case NAME_POWERUP_REMOVE_ALL:
        guest_thiscall(POWERUPS_REMOVE_ALL_VA, powerups, 0, NULL);
        return 0;
    case NAME_POWERUP_GET_NUM:
        script_push_integer(L, GUEST(const PowerupList, powerups)->count);
        return 1;
    default:
        return 0;
    }
}

/* the state in ecx, plain ret; a vec3 and three saved registers; the number of results */
void script_glue_powerup_natives(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    g_eax = (uint32_t)powerup_natives(g_ecx, entry - 0x0Cu);
    g_esp = entry;
    guest_return(0);
}

/* ---------------------------------------------------------------- missions */
typedef struct {
    uint8_t  unknown_0x00[0x08];
    uint32_t script;             /* +0x08 */
    uint8_t  unknown_0x0C[0x50];
    int32_t  table;              /* +0x5C  the reference to its script table */
} ScriptMission;
_Static_assert(offsetof(ScriptMission, script) == 0x08, "ScriptMission layout");
_Static_assert(offsetof(ScriptMission, table) == 0x5C, "ScriptMission layout");

/* 0x00070740: push a mission's (or a zone's) table on a script's stack. */
static void mission_push_table(const ScriptMission *mission, uint32_t L) { script_push_kept(L, mission->table); }

/* thiscall (state), ret 4, nothing saved; no caller reads a result */
void script_glue_mission_push_table(void)
{
    mission_push_table(GUEST(const ScriptMission, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x00070750: call a function of a mission's table by name ("Start", "Stop"), if it has it, with the table.
 * With it one value is taken off the stack after, without it two. */
static void mission_call(const ScriptMission *mission, uint32_t name)
{
    script_push_kept(mission->script, mission->table);
    script_push_named(mission->script, script_top(mission->script), name);
    if (script_is_function(mission->script, script_top(mission->script))) {
        script_push_kept(mission->script, mission->table);
        script_run(mission->script, 1, 0);
    } else {
        script_pop_one(mission->script);
    }
    script_pop_one(mission->script);
}

/* thiscall (name), ret 4, one saved register; no caller reads a result */
void script_glue_mission_call(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 4u;
    mission_call(GUEST(const ScriptMission, g_ecx), name);
    g_esp = entry;
    guest_return(4);
}

/* 0x00070880: switch a mission on or off, if it is not already so. On: its objectives hear Init and its script Start;
 * off: those that run are stopped, and its script hears Stop. */
#define MISSION_CALL_VA           0x00070750u  /* thiscall (name): mission_call */
#define MISSION_OBJECTIVES_VA     0x0025FC6Cu  /* the running mission's ring of objectives, or 0 */
#define NAME_START_VA             0x0022B7C4u
#define NAME_STOP_VA              0x0022B7BCu
enum { OBJECTIVE_STARTED = 1 };                /* what 0x0006DF10 puts at an objective's +0x48 */
typedef struct {
    uint8_t  unknown_0x00[0x08];
    uint32_t script;             /* +0x08 */
    uint8_t  is_on;              /* +0x0C */
    uint8_t  unknown_0x0D[0x53];
    uint32_t objectives;         /* +0x60  a ring of RunningNode: its first node */
} SwitchedMission;
_Static_assert(offsetof(SwitchedMission, is_on) == 0x0C, "SwitchedMission layout");
_Static_assert(offsetof(SwitchedMission, objectives) == 0x60, "SwitchedMission layout");

static void mission_switch_on(uint32_t self, uint32_t ring)
{
    static const uint32_t start = NAME_START_VA;
    SwitchedMission *mission = GUEST(SwitchedMission, self);
    GUEST_U32(MISSION_OBJECTIVES_VA) = ring;
    mission->is_on = 1;
    for (uint32_t node = mission->objectives; node != ring; node = GUEST(const RunningNode, node)->next)
        objective_ask(GUEST(const RunningNode, node)->objective, NAME_INIT_VA, 0, 0, 0);
    guest_thiscall(MISSION_CALL_VA, self, 1, &start);
}

static void mission_switch_off(uint32_t self, uint32_t ring)
{
    static const uint32_t stop = NAME_STOP_VA;
    SwitchedMission *mission = GUEST(SwitchedMission, self);
    for (uint32_t node = mission->objectives; node != ring; node = GUEST(const RunningNode, node)->next) {
        const uint32_t objective = GUEST(const RunningNode, node)->objective;
        if (GUEST(const Objective, objective)->unknown_0x48 == OBJECTIVE_STARTED)
            objective_stop(objective, (uint32_t)script_top(mission->script) + 1u, 0);
    }
    guest_thiscall(MISSION_CALL_VA, self, 1, &stop);
    mission->is_on = 0;
    GUEST_U32(MISSION_OBJECTIVES_VA) = 0;
}

static void mission_switch(uint32_t self, bool on)
{
    const uint32_t ring = self + (uint32_t)offsetof(SwitchedMission, objectives);
    const bool is_on = GUEST(const SwitchedMission, self)->is_on != 0;
    if (!is_on && on)
        mission_switch_on(self, ring);
    else if (is_on && !on)
        mission_switch_off(self, ring);
}

/* thiscall (a byte), ret 4, up to four saved registers; no caller reads a result */
void script_glue_mission_switch(void)
{
    const uint32_t entry = g_esp;
    const bool on = (guest_arg(0) & 0xFFu) != 0;
    g_esp = entry - 16u;
    mission_switch(g_ecx, on);
    g_esp = entry;
    guest_return(4);
}

/* ---------------------------------------------------------------- functions of the front end's parts
 * A part of the front end, or of the controls, has a table of script functions. The two kinds are called the
 * same way by two routines: (name, first argument's index, not used), natives of the part first; the arguments
 * are those from the index to the top of the front end's stack, the result how many results are left there. */
#define FRONT_END_STATE_VA       0x000FBCB0u /* () -> the front end's script state */
#define SCREEN_PART_RUNNING_VA   0x000F8DC0u /* () -> the part whose script now runs, or 0 */
#define SCREEN_PART_CALL_VA      0x000F8E50u
#define SCREEN_PART_REMOTE_VA    0x000FE730u /* the native `CallRemote`: (path of the part, name, ...) */
#define CONTROL_PART_RUNNING_VA  0x000FD780u
#define CONTROL_PART_CALL_VA     0x000FD8F0u
#define CONTROL_PART_REMOTE_VA   0x000FFBD0u

static uint32_t front_end_script(void) { return guest_thiscall(FRONT_END_STATE_VA, 0, 0, NULL); }

/* 0x000FDA50: call a function of a part of the controls with the `count` values on top of the stack, and have
 * exactly `wanted` results of it: those too many are taken off, those missing are nil. */
static void control_part_call(uint32_t part, uint32_t name, uint32_t unused, int32_t count, int32_t wanted)
{
    const int32_t first = script_top(front_end_script()) + (1 - count);
    const uint32_t arguments[3] = { name, (uint32_t)first, unused };
    int32_t results = (int32_t)guest_thiscall(CONTROL_PART_CALL_VA, part, 3, arguments);
    for (; results > wanted; results--)
        script_pop_one(front_end_script());
    for (; results < wanted; results++)
        script_push_nil(front_end_script());
}

/* thiscall (name, not used, how many arguments, how many results), ret 0x10; three saved registers; no caller
 * reads a result */
void script_glue_control_part_call(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0), unused = guest_arg(1);
    const int32_t count = (int32_t)guest_arg(2), wanted = (int32_t)guest_arg(3);
    g_esp = entry - 12u;
    control_part_call(g_ecx, name, unused, count, wanted);
    g_esp = entry;
    guest_return(16);
}

/* 0x000FE780, 0x000FFC30: the native `Call`(name, ...) of the front end's library and of the controls': a
 * function of the part whose script now runs, with the arguments after the name. Without such a part it goes on
 * as `CallRemote`, whose first argument is a part's path. */
static int32_t script_call_own_part(uint32_t L, uint32_t running_va, uint32_t call_va, uint32_t remote_va)
{
    const uint32_t part = guest_thiscall(running_va, 0, 0, NULL);
    if (!part)
        return (int32_t)guest_thiscall(remote_va, L, 0, NULL);
    const uint32_t arguments[3] = { script_string(L, 1), 2, 1 };
    return (int32_t)guest_thiscall(call_va, part, 3, arguments);
}

/* both: the state in ecx, plain ret, two saved registers; the number of results */
void script_glue_screen_call(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = (uint32_t)script_call_own_part(g_ecx, SCREEN_PART_RUNNING_VA, SCREEN_PART_CALL_VA, SCREEN_PART_REMOTE_VA);
    g_esp = entry;
    guest_return(0);
}
void script_glue_control_call(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = (uint32_t)script_call_own_part(g_ecx, CONTROL_PART_RUNNING_VA, CONTROL_PART_CALL_VA, CONTROL_PART_REMOTE_VA);
    g_esp = entry;
    guest_return(0);
}

/* 0x00114B40: tell the scripts of something that happens to an object ("Fired", "abducted", "holobobed"): the
 * function they registered for it gets the event's name, the object's name and one thing more, or -1 for
 * nothing. */
#define SCRIPT_EVENT_LISTENER_VA 0x002867A0u  /* -> the reference of that function */
#define SCRIPT_EVENT_TELL_VA     0x00114570u  /* thiscall (event, name, what else) */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t description; } EventObject;             /* +0x10 */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t name; } EventObjectDescription;         /* +0x0C  a string */
_Static_assert(offsetof(EventObject, description) == 0x10, "EventObject layout");
_Static_assert(offsetof(EventObjectDescription, name) == 0x0C, "EventObjectDescription layout");

static void named_event_tell(const EventObject *object, uint32_t event, uint32_t what_else)
{
    const uint32_t name = GUEST(const EventObjectDescription, object->description)->name;
    const uint32_t args[3] = { event, name, what_else };
    guest_thiscall(SCRIPT_EVENT_TELL_VA, GUEST_U32(SCRIPT_EVENT_LISTENER_VA), 3, args);
}

/* thiscall, (event, what else); ret 8; nothing saved; the callers read no result. A script runs:
 * script_writes_decline. */
void script_glue_named_event_tell(void)
{
    const uint32_t entry = g_esp, event = guest_arg(0), what_else = guest_arg(1);
    named_event_tell(GUEST(const EventObject, g_ecx), event, what_else);
    g_esp = entry;
    guest_return(8);
}

/* 0x001063E0: bind the natives of every object (0x0010B660) and the six of one that has health to a library. */
#define OBJECT_NATIVES_BIND_VA  0x0010B660u  /* registers: state, library */
#define HEALTH_BINDINGS_VA      0x00235820u  /* GetHealth, GetHealthFrac, SetHealth, IsActor, Set...Immunity */
enum { HEALTH_BINDINGS = 6 };

static void health_natives_bind(uint32_t L, uint32_t library)
{
    const uint32_t arguments[3] = { library, HEALTH_BINDINGS_VA, HEALTH_BINDINGS };
    guest_call(OBJECT_NATIVES_BIND_VA, L, library, 0, NULL);
    guest_thiscall(SCRIPT_BIND_ALL_VA, L, 3, arguments);
}

/* registers: the state in ecx, the library's name in edx; plain ret, two saved registers; the one caller reads no result */
void script_glue_health_natives_bind(void)
{
    const uint32_t entry = g_esp, library = g_edx;
    g_esp = entry - 8u;
    health_natives_bind(g_ecx, library);
    g_esp = entry;
    guest_return(0);
}

/* 0x00070F90: mission.RemoveRegionMarker(region) */
#define REGION_MARKERS_VA       0x0025FC68u
#define REGION_MARKER_REMOVE_VA 0x0006D560u  /* thiscall (name) */
static void mission_remove_region_marker(uint32_t L)
{
    const uint32_t markers = GUEST_U32(REGION_MARKERS_VA), name = script_string(L, 1);
    guest_thiscall(REGION_MARKER_REMOVE_VA, markers, 1, &name);
}

/* the state in ecx, plain ret, one saved register, no results */
void script_glue_mission_remove_region_marker(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    mission_remove_region_marker(g_ecx);
    g_esp = entry;
    g_eax = 0;
    guest_return(0);
}

/* ---------------------------------------------------------------- the `driver` library
 *
 * The title object (0x00250B6C, +0x24) answers it: the natives all go through 0x000DDC10 to its method
 * +0x54, which is 0x000DDA20. */
#define DRIVER_NATIVE_VA        0x000DDC10u
#define DRIVER_LIBRARY_BIND_VA  0x000DDA00u  /* thiscall on the state: the nine others, as `driver` */
#define SCRIPT_BIND_GLOBAL_VA   0x001392F0u  /* (library or 0, name, function, name's hash) */
#define WORD_USES_VA            0x00233AA0u  /* "uses" */
#define WORD_RELEASE_VA         0x0022A3F4u  /* "release" */
#define WORD_XBOX_VA            0x00233FE4u  /* "Xbox" */
#define NAME_USES               0x1D7F02C9u
#define NAME_DEBUG              0x1C329AB7u
#define NAME_GET_BUILD_TYPE     0x51ED4101u
#define NAME_LAUNCH_XBE         0x1A48091Eu
#define NAME_GET_PLATFORM       0x5B33F583u
#define NAME_GET_FRAME_RATE     0xA5903DAFu
#define NAME_GET_IP_ADDRESS     0xA64FB0C3u
#define NAME_GET_BUILD_STRING   0xA9CF023Au
#define NAME_QUIT               0xB4729720u
#define NAME_GET_REAL_TIME      0xD626F301u
#define NAME_CREATE_MODE        0xD656A60Du
#define TITLE_SCRIPTS_BEGIN     0x149B61E5u  /* two words nobody has found the text of */
#define TITLE_QUESTION_4EAC8AFF 0x4EAC8AFFu
#define TITLE_BUILD_STRING      0x589587CAu
#define LAUNCH_IMAGE_VA         0x000B1E84u  /* stdcall (path or 0, data): the Xbox library's; does not return */
#define IP_ADDRESS_VA           0x0019F240u  /* () -> "0.0.0.0" */
#define REAL_MILLISECONDS_VA    0x000D83E0u  /* () */
#define TITLE_MODE_SET_VA       0x000DABA0u  /* thiscall (mode) -> the one before */
#define SECONDS_PER_MILLISECOND_VA 0x00226178u   /* 0.001 */
enum { BUILD_STRING_BYTES = 0x50, TITLE_QUITS = 1 };
typedef struct {
    uint32_t vtable;
    uint32_t frame_rate;         /* +0x04  a float, as bits */
    uint8_t  unknown_0x08[0x0C];
    uint32_t flags;              /* +0x14 */
} ScriptedTitle;
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t mode_create;        /* +0x28  (name) -> the mode, or 0 */
    uint8_t  unknown_0x2C[0x0C];
    uint32_t tell;               /* +0x38  (what, a word more) */
    uint8_t  unknown_0x3C[0x14];
    uint32_t script;             /* +0x50  () -> the state of its scripts */
    uint32_t unknown_0x54;
    uint32_t describe;           /* +0x58  (what, to, size) -> a string */
} ScriptedTitleMethods;
_Static_assert(offsetof(ScriptedTitle, flags) == 0x14, "ScriptedTitle layout");
_Static_assert(offsetof(ScriptedTitleMethods, tell) == 0x38, "ScriptedTitleMethods layout");
_Static_assert(offsetof(ScriptedTitleMethods, script) == 0x50, "ScriptedTitleMethods layout");
_Static_assert(offsetof(ScriptedTitleMethods, describe) == 0x58, "ScriptedTitleMethods layout");

static const ScriptedTitleMethods *scripted_title_methods(uint32_t title)
{
    return GUEST(const ScriptedTitleMethods, GUEST_U32(title));
}
static uint32_t title_script(uint32_t title)
{
    return guest_thiscall(scripted_title_methods(title)->script, title, 0, NULL);
}

/* 0x000DABD0 (slot +0x38 of the vtable 0x00233A40; the classes on top of it hand on to it): the title is told
 * or asked something. When a level's scripts begin they are given `uses` and the library `driver`; the
 * answers: this build "uses" debug, and yes to a question whose name is not known. */
static uint32_t title_told(uint32_t title, uint32_t what, uint32_t word)
{
    static const uint32_t uses[4] = { 0, WORD_USES_VA, DRIVER_NATIVE_VA, NAME_USES };
    switch (what) {
    case TITLE_SCRIPTS_BEGIN:
        guest_thiscall(SCRIPT_BIND_GLOBAL_VA, title_script(title), 4, uses);
        guest_thiscall(DRIVER_LIBRARY_BIND_VA, title_script(title), 0, NULL);
        return 0;
    case NAME_USES:
        return word == NAME_DEBUG;
    default:
        return what == TITLE_QUESTION_4EAC8AFF;
    }
}

/* thiscall (what, a word more); ret 8; one saved register */
void script_glue_title_told(void)
{
    const uint32_t entry = g_esp, what = guest_arg(0), word = guest_arg(1);
    g_esp = entry - 4u;
    g_eax = title_told(g_ecx, what, word);
    g_esp = entry;
    guest_return(8);
}

/* seconds since the console was started. The milliseconds, unsigned, are left in `parked`. */
static void driver_push_real_time(uint32_t L, uint32_t *parked)
{
    const uint32_t now = guest_call(REAL_MILLISECONDS_VA, 0, 0, 0, NULL);
    double milliseconds = (int32_t)now;
    uint32_t bits;
    *parked = now;
    if ((int32_t)now < 0)
        milliseconds = x87_add(milliseconds, 4294967296.0);
    const float seconds = (float)x87_mul(milliseconds, *GUEST(const float, SECONDS_PER_MILLISECOND_VA));
    memcpy(&bits, &seconds, sizeof bits);
    guest_thiscall(SCRIPT_PUSH_FLOAT_VA, L, 1, &bits);
}

static void driver_launch(uint32_t L)
{
    const uint32_t launch[2] = { script_is_string(L, 1) ? script_string(L, 1) : 0, 0 };
    guest_thiscall(LAUNCH_IMAGE_VA, 0, 2, launch);
}

static void driver_uses(uint32_t title, uint32_t L)
{
    const uint32_t name = script_string(L, 1);
    if (name) {
        const uint32_t ask[2] = { NAME_USES, name_hash(name) };
        guest_thiscall(scripted_title_methods(title)->tell, title, 2, ask);
    }
}

static void driver_create_mode(uint32_t title, uint32_t L)
{
    const uint32_t name = script_string(L, 1);
    const uint32_t mode = guest_thiscall(scripted_title_methods(title)->mode_create, title, 1, &name);
    if (mode)
        guest_thiscall(TITLE_MODE_SET_VA, title, 1, &mode);
}

/* 0x000DDA20 (slot +0x54 of the title object's vtables): the natives of `driver`, by the hash of the name. The
 * answer to `uses` is not handed to the script (kept). Returns how many results are on its stack. */
static uint32_t driver_native(uint32_t title_va, uint32_t *name_slot, uint32_t L, uint32_t text_va)
{
    ScriptedTitle *title = GUEST(ScriptedTitle, title_va);
    const uint32_t describe[3] = { TITLE_BUILD_STRING, text_va, BUILD_STRING_BYTES };
    switch (*name_slot) {
    case NAME_GET_BUILD_TYPE: script_push_string(L, WORD_RELEASE_VA); return 1;
    case NAME_GET_PLATFORM:   script_push_string(L, WORD_XBOX_VA); return 1;
    case NAME_GET_FRAME_RATE: guest_thiscall(SCRIPT_PUSH_FLOAT_VA, L, 1, &title->frame_rate); return 1;
    case NAME_GET_IP_ADDRESS: script_push_string(L, guest_call(IP_ADDRESS_VA, 0, 0, 0, NULL)); return 1;
    case NAME_GET_BUILD_STRING:
        script_push_string(L, guest_thiscall(scripted_title_methods(title_va)->describe, title_va, 3, describe));
        return 1;
    case NAME_GET_REAL_TIME:  driver_push_real_time(L, name_slot); return 1;
    case NAME_QUIT:           title->flags |= TITLE_QUITS; return 0;
    case NAME_LAUNCH_XBE:     driver_launch(L); return 0;
    case NAME_USES:           driver_uses(title_va, L); return 0;
    case NAME_CREATE_MODE:    driver_create_mode(title_va, L); return 0;
    default:                  return 0;
    }
}

/* thiscall (name's hash, state); ret 8; the build string's text is a local above two saved registers */
void script_glue_driver_native(void)
{
    const uint32_t entry = g_esp, L = guest_arg(1);
    g_esp = entry - 0x58u;
    g_eax = driver_native(g_ecx, GUEST(uint32_t, entry + 4u), L, entry - BUILD_STRING_BYTES);
    g_esp = entry;
    guest_return(8);
}

/* 0x000E4540: the `graphics` library: its own natives as fields of one table, the three groups that other
 * routines give, and `graphics.warp` with its one. PrintDmaInfo and ResetDmaInfo do nothing in this build. */
#define GRAPHICS_LIBRARY_VA     0x00234508u  /* "graphics" */
#define GRAPHICS_WARP_LIBRARY_VA 0x002344A8u /* "graphics.warp" */
#define GRAPHICS_BUFFERS_BIND_VA 0x000E44C0u /* all three: thiscall on the state (): KeepFrontBuffer and four more */
#define GRAPHICS_FOG_BIND_VA    0x000E3E20u  /* `graphics.fog` */
#define GRAPHICS_LIGHT_BIND_VA  0x000E4320u  /* `graphics.light` */
#define NATIVE_NOTHING_VA       0x000C7CA0u  /* returns 0 */
static const NamedNative k_graphics_natives[] = {
    { 0x002345F0u, 0x000E38B0u },            /* SetScreenRatio */
    { 0x002345E0u, 0x000E3980u },            /* GetScreenRatio */
    { 0x002330FCu, 0x000E39D0u },            /* SetMode */
    { 0x002345D8u, 0x000E3A20u },            /* GetMode */
    { 0x002345C8u, 0x000E3A60u },            /* SetRefreshRate */
    { 0x002345B8u, 0x000E3AB0u },            /* GetRefreshRate */
    { 0x002345A8u, 0x000E3AF0u },            /* GetVideoMode */
    { 0x0023459Cu, 0x000E3B60u },            /* SetFilter */
    { 0x0023458Cu, 0x000E3B80u },            /* SetFilterColor */
    { 0x00234580u, 0x000E3BE0u },            /* SetFrame */
    { 0x0023456Cu, 0x000E3B30u },            /* SetScreenPosition */
    { 0x0023455Cu, 0x000E3C00u },            /* SetGammaRamp */
    { 0x00234544u, 0x000E3C40u },            /* SetTerrainTextureScale */
    { 0x00234534u, NATIVE_NOTHING_VA },      /* PrintDmaInfo */
    { 0x00234524u, NATIVE_NOTHING_VA },      /* ResetDmaInfo */
};
static const NamedNative k_graphics_warp_natives[] = { { 0x00234494u, 0x000E43F0u } };     /* SetMaterialVariant */

static void graphics_library_open(uint32_t L)
{
    for (unsigned i = 0; i < sizeof k_graphics_natives / sizeof k_graphics_natives[0]; i++) {
        const uint32_t arguments[4] = { GRAPHICS_LIBRARY_VA, k_graphics_natives[i].name, k_graphics_natives[i].function, 0 };
        guest_thiscall(SCRIPT_BIND_GLOBAL_VA, L, 4, arguments);
    }
    guest_thiscall(GRAPHICS_BUFFERS_BIND_VA, L, 0, NULL);
    guest_thiscall(GRAPHICS_FOG_BIND_VA, L, 0, NULL);
    guest_thiscall(GRAPHICS_LIGHT_BIND_VA, L, 0, NULL);
    library_open(L, GRAPHICS_WARP_LIBRARY_VA);
    library_add(L, k_graphics_warp_natives, 1);
    script_pop_one(L);
}

/* the state in ecx; plain ret, by a tail jump; one saved register; its caller (0x0005A4D4) reads no result. The
 * script state allocates as it grows: script_writes_decline. */
void script_glue_graphics_library_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    graphics_library_open(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ---------------------------------------------------------------- the `sound` library
 *
 * 0x000D0AB0: every native of the script library `sound` (0x000D1770 registers 27); the name's hash is bound to
 * each. The six about attenuation and distances do nothing in this build. */
#define SOUND_MANAGER_AT_VA      0x0024B87Cu  /* -> the sound manager */
#define SOUND_PLACES_AT_VA       0x002789ACu  /* -> the sounds and zones that have a place in the world */
#define SOUND_CUE_FIND_VA        0x000D1870u  /* thiscall on the manager (name) -> the cue, or 0 */
#define SOUND_CUE_PICK_VA        0x000D17F0u  /* thiscall on a cue () -> one of its sounds */
#define SOUND_PLAY_LOOSE_VA      0x000D19D0u  /* manager (sound, 0) */
#define SOUND_VOLUMES_SET_VA     0x000D1D80u  /* manager (categories, volume) */
#define SOUND_VOLUMES_FADE_VA    0x000D1DC0u  /* manager (categories, volume, seconds) */
#define SOUND_CATEGORIES_STOP_VA 0x000D1CF0u  /* manager (categories), as the next two */
#define SOUND_CATEGORIES_HOLD_VA 0x000D1C10u
#define SOUND_CATEGORIES_FREE_VA 0x000D1C80u
#define SOUND_MODE_SET_VA        0x000D0430u  /* manager (0, 1, 2) */
#define SOUND_VOICES_LOG_VA      0x00029B30u  /* does nothing in this build */
#define SOUND_HANDLE_FIND_VA     0x000D09B0u  /* registers: handle -> its SoundHandle, or 0 */
#define SOUND_HANDLE_TAKE_VA     0x000D0960u  /* registers: where the handle goes -> its SoundHandle, or 0 */
#define SOUND_HANDLE_LOAD_VA     0x000CFBA0u  /* on a SoundHandle (sound) */
#define SOUND_HANDLE_PLAY_VA     0x000CFC00u  /* (sound, start it afresh) */
#define SOUND_HANDLE_STOP_VA     0x000CFCE0u  /* () */
#define SOUND_HANDLE_AT_END_VA   0x000D39F0u  /* (handle, state, index of the function to call) */
#define SOUND_VOLUME_MOVE_VA     0x000CFE90u  /* on a playing sound (volume, seconds, stop when it is silent) */
#define SOUND_PLACE_POINT_VA     0x000D3350u  /* on the places (sound, point, two floats) */
#define SOUND_PLACE_POINT_AGAIN_VA 0x000D32E0u /* (cue, point, the two, shortest and longest wait) */
#define SOUND_PLACE_NONE_VA      0x000D3420u  /* (sound) */
#define SOUND_PLACE_NONE_AGAIN_VA 0x000D33C0u /* (cue, the two waits) */
#define SOUND_PLACE_BOX_VA       0x000D34F0u  /* (sound, the world to the box) */
#define SOUND_PLACE_BOX_AGAIN_VA 0x000D3480u  /* (cue, the same, the two waits) */
#define SOUND_PLACE_ZONE_VA      0x000D3550u  /* (the same, volume, settings of its reverb or 0) */
#define SOUND_CATEGORY_BIT_VA    0x0007DCD0u  /* registers: name -> al, the category's bit or 0 */
#define SOUND_CATEGORIES_VA      0x00233018u  /* uint32_t[8]: the same names */
#define SOUND_REVERB_TYPE        0x78E49743u  /* type CRC; the word is not known */
#define SOUND_MODIFIER_FADE_VA   0x00232960u  /* 1 / 60 s, the shortest */
#define SOUND_STOP_FADE_VA       0x00233000u  /* 1e-6: less is at once */
#define SOUND_TURN_ABOUT_VA      0x000D55D0u  /* registers: out, axis; (angle) */
#define SOUND_PLACEMENT_VA       0x000D5FD0u  /* thiscall on the matrix (place, turn, size) */
#define SOUND_PLACEMENT_INVERT_VA 0x000D6110u /* registers: out, matrix */
#define SOUND_MODE_0             0x8612F5A1u  /* arguments of sound.SetMode; the words are not known */
#define SOUND_MODE_1             0xEAA76A5Au
#define SOUND_MODE_2             0xEFB31128u
#define SOUND_PITCH_CHANGED      0x02u
enum { SOUND_CATEGORY_COUNT = 8 };

typedef struct { uint32_t unknown_0x00, playing; } SoundHandle;              /* +0x04  PlayingSoundPart *, or 0 */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    float    pitch;              /* +0x1C */
    uint8_t  unknown_0x20[0x20];
    uint32_t bank;               /* +0x40 */
    uint8_t  unknown_0x44[2];
    uint8_t  flags;              /* +0x46 */
} PlayingSoundPart;
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t duration; } SoundBankPart;               /* +0x0C  a float */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t set_reverb, load_bank; } SoundManagerMethods;   /* +0x18, +0x1C */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t find; } SoundDataMethods;                /* +0x10  (type, name) */
_Static_assert(offsetof(PlayingSoundPart, bank) == 0x40, "PlayingSoundPart layout");
_Static_assert(offsetof(PlayingSoundPart, flags) == 0x46, "PlayingSoundPart layout");

/* The original's locals, at its own addresses: it keeps them on a multiple of 16. The categories are written as
 * a byte and passed as a whole word, the rest as the stack had it (kept). */
typedef struct {
    uint8_t unknown_0x00[0x10];
    union { uint8_t categories; uint32_t word; } first;                      /* +0x10 */
    union { uint8_t categories, stop; uint32_t handle, word; } second;       /* +0x14 */
    uint32_t unknown_0x18;
    float   point[3];            /* +0x1C */
    float   size[3];             /* +0x28 */
    float   other[3];            /* +0x34 */
    float   turn[4];             /* +0x40 */
    float   matrix[2][16];       /* +0x50 */
} SoundNativeFrame;
_Static_assert(offsetof(SoundNativeFrame, point) == 0x1C, "SoundNativeFrame layout");
_Static_assert(offsetof(SoundNativeFrame, turn) == 0x40, "SoundNativeFrame layout");
_Static_assert(offsetof(SoundNativeFrame, matrix) == 0x50, "SoundNativeFrame layout");
_Static_assert(sizeof(SoundNativeFrame) == 0xD0, "SoundNativeFrame layout");
#define SOUND_FRAME_AT(field) (frame_va + (uint32_t)offsetof(SoundNativeFrame, field))

static uint32_t sound_float_bits(float value) { uint32_t bits; memcpy(&bits, &value, sizeof bits); return bits; }
static uint32_t sound_manager_call(uint32_t va, unsigned count, const uint32_t *arguments)
{
    return guest_thiscall(va, GUEST_U32(SOUND_MANAGER_AT_VA), count, arguments);
}
static void sound_places_call(uint32_t va, unsigned count, const uint32_t *arguments)
{
    guest_thiscall(va, GUEST_U32(SOUND_PLACES_AT_VA), count, arguments);
}
static uint32_t sound_cue_named(uint32_t L, int32_t index)
{
    const uint32_t name = script_hash(L, index);
    return sound_manager_call(SOUND_CUE_FIND_VA, 1, &name);
}
static uint32_t sound_cue_pick(uint32_t cue) { return guest_thiscall(SOUND_CUE_PICK_VA, cue, 0, NULL); }
static uint32_t sound_of_handle(uint32_t handle) { return guest_call(SOUND_HANDLE_FIND_VA, handle, 0, 0, NULL); }
static uint32_t sound_of_script(uint32_t L) { return sound_of_handle((uint32_t)script_integer(L, 1)); }
static void script_push_bool(uint32_t L, bool value) { script_ask(SCRIPT_PUSH_BOOL_VA, L, value); }

static void script_vector(uint32_t L, int32_t index, float out[3])
{
    for (int axis = 2; axis >= 0; axis--)
        out[axis] = script_number(L, index + axis);
}

static float sound_volume_limited(float volume)
{
    return volume > 0.0f ? (volume > 1.0f ? 1.0f : volume) : 0.0f;
}

/* what a script names from `index` on: a bit for each category it knows; *index ends past them */
static uint8_t sound_category_bit(uint32_t name)
{
    for (uint32_t i = 0; i < SOUND_CATEGORY_COUNT; i++)
        if (GUEST(const uint32_t, SOUND_CATEGORIES_VA)[i] == name)
            return (uint8_t)(1u << i);
    return 0;
}
static uint8_t sound_categories_named(uint32_t L, int32_t index)
{
    uint8_t categories = 0;
    for (; script_is_string(L, index); index++)
        categories |= sound_category_bit(script_hash(L, index));
    return categories;
}
static uint8_t sound_volume_categories(uint32_t L, int32_t *index)
{
    uint8_t categories = 0;
    for (; script_is_string(L, *index); ++*index)
        categories |= (uint8_t)guest_call(SOUND_CATEGORY_BIT_VA, script_hash(L, *index), 0, 0, NULL);
    return categories;
}

/* reverb settings by name, 0: none */
static uint32_t sound_reverb_named(uint32_t L, int32_t index)
{
    const uint32_t store = guest_call(SCRIPT_TYPE_STORE_VA, 0, 0, 0, NULL);
    const SoundDataMethods *methods = GUEST(const SoundDataMethods, GUEST_U32(store));
    const uint32_t wanted[2] = { SOUND_REVERB_TYPE, script_hash(L, index) };
    return guest_thiscall(methods->find, store, 2, wanted);
}

/* Play(cue[, function, handle]): the handle of the sound, started afresh; the function is called when it ends */
static int32_t sound_play(uint32_t L, uint32_t frame_va)
{
    SoundNativeFrame *f = GUEST(SoundNativeFrame, frame_va);
    const uint32_t cue = sound_cue_named(L, 1);
    uint32_t handle, sound;
    if (!cue)
        return 0;
    const uint32_t start[2] = { sound_cue_pick(cue), 1 };
    f->second.handle = 0;
    if (script_is_number(L, 3)) {
        handle = (uint32_t)script_integer(L, 3);
        sound = sound_of_handle(handle);
    } else {
        sound = guest_call(SOUND_HANDLE_TAKE_VA, SOUND_FRAME_AT(second), 0, 0, NULL);
        handle = f->second.handle;
    }
    if (!sound)
        return 0;
    guest_thiscall(SOUND_HANDLE_PLAY_VA, sound, 2, start);
    const uint32_t at_end[3] = { handle, L, 2 };
    guest_thiscall(SOUND_HANDLE_AT_END_VA, sound, 3, at_end);
    script_push_integer(L, (int32_t)handle);
    return 1;
}

/* PreLoad(cue): a handle for a sound that is made ready and does not start */
static int32_t sound_preload(uint32_t L, uint32_t frame_va)
{
    SoundNativeFrame *f = GUEST(SoundNativeFrame, frame_va);
    const uint32_t cue = sound_cue_named(L, 1);
    if (!cue)
        return 0;
    const uint32_t picked = sound_cue_pick(cue);
    f->first.word = 0;
    const uint32_t sound = guest_call(SOUND_HANDLE_TAKE_VA, SOUND_FRAME_AT(first), 0, 0, NULL);
    if (!sound)
        return 0;
    guest_thiscall(SOUND_HANDLE_LOAD_VA, sound, 1, &picked);
    script_push_integer(L, (int32_t)f->first.word);
    return 1;
}

/* Stop(handle[, seconds]) */
static void sound_stop(uint32_t L)
{
    const uint32_t sound = sound_of_script(L);
    if (!sound)
        return;
    if (script_is_number(L, 2)) {
        script_ask(SCRIPT_NUMBER_VA, L, 2);
        if (guest_pop_st0() > (double)*GUEST(const float, SOUND_STOP_FADE_VA)) {
            const uint32_t fade[3] = { 0, sound_float_bits(script_number(L, 2)), 1 };
            guest_thiscall(SOUND_VOLUME_MOVE_VA, GUEST(const SoundHandle, sound)->playing, 3, fade);
            return;
        }
    }
    guest_thiscall(SOUND_HANDLE_STOP_VA, sound, 0, NULL);
}

/* SetVolume(handle, volume[, seconds, stop then]) */
static void sound_set_volume(uint32_t L, uint32_t frame_va)
{
    SoundNativeFrame *f = GUEST(SoundNativeFrame, frame_va);
    const uint32_t sound = sound_of_script(L);
    if (!sound || !GUEST(const SoundHandle, sound)->playing)
        return;
    const float seconds = script_is_number(L, 3) ? script_number(L, 3) : 0.0f;
    f->second.stop = script_is_number(L, 4) && script_integer(L, 4) != 0;
    const float volume = script_number(L, 2);
    const uint32_t change[3] = { sound_float_bits(volume), sound_float_bits(seconds), f->second.word };
    guest_thiscall(SOUND_VOLUME_MOVE_VA, GUEST(const SoundHandle, sound)->playing, 3, change);
}

/* SetPitch(handle, pitch) */
static void sound_set_pitch(uint32_t L)
{
    const uint32_t sound = sound_of_script(L);
    if (!sound || !GUEST(const SoundHandle, sound)->playing)
        return;
    const float pitch = script_number(L, 2);
    PlayingSoundPart *playing = GUEST(PlayingSoundPart, GUEST(const SoundHandle, sound)->playing);
    playing->flags |= SOUND_PITCH_CHANGED;
    playing->pitch = pitch;
}

/* GetDuration(handle): nil for a sound that is over */
static void sound_get_duration(uint32_t L)
{
    const uint32_t sound = sound_of_script(L), playing = sound ? GUEST(const SoundHandle, sound)->playing : 0;
    if (!playing) {
        script_push_nil(L);
        return;
    }
    const uint32_t bank = GUEST(const PlayingSoundPart, playing)->bank;
    guest_thiscall(SCRIPT_PUSH_FLOAT_VA, L, 1, &GUEST(const SoundBankPart, bank)->duration);
}

/* PlayUnattached(cue): no handle */
static void sound_play_unattached(uint32_t L)
{
    const uint32_t cue = sound_cue_named(L, 1);
    if (!cue)
        return;
    const uint32_t start[2] = { sound_cue_pick(cue), 0 };
    sound_manager_call(SOUND_PLAY_LOOSE_VA, 2, start);
}

/* SetVolumeCategory(volume, categories ...) */
static void sound_set_volume_category(uint32_t L, uint32_t frame_va)
{
    SoundNativeFrame *f = GUEST(SoundNativeFrame, frame_va);
    const float volume = sound_volume_limited(script_number(L, 1));
    int32_t index = 2;
    f->first.categories = 0;
    f->first.categories = sound_volume_categories(L, &index);
    const uint32_t change[2] = { f->first.word, sound_float_bits(volume) };
    sound_manager_call(SOUND_VOLUMES_SET_VA, 2, change);
}

/* SetVolumeModifierCategory(volume, categories ...[, seconds]) */
static void sound_set_volume_modifier(uint32_t L, uint32_t frame_va)
{
    SoundNativeFrame *f = GUEST(SoundNativeFrame, frame_va);
    const float volume = sound_volume_limited(script_number(L, 1)), shortest = *GUEST(const float, SOUND_MODIFIER_FADE_VA);
    float seconds = shortest;
    int32_t index = 2;
    f->second.categories = 0;
    f->second.categories = sound_volume_categories(L, &index);
    if (script_is_number(L, index)) {
        script_ask(SCRIPT_NUMBER_VA, L, index);
        const double given = guest_pop_st0();
        if (!((double)shortest > given))
            seconds = (float)given;
    }
    const uint32_t change[3] = { f->second.word, sound_float_bits(volume), sound_float_bits(seconds) };
    sound_manager_call(SOUND_VOLUMES_FADE_VA, 3, change);
}

/* PauseCategory, StopCategory (categories ...) and ResumeCategory, which has the byte in the other word */
static void sound_categories_do(uint32_t L, uint32_t va, uint32_t categories_va)
{
    *GUEST(uint8_t, categories_va) = 0;
    *GUEST(uint8_t, categories_va) = sound_categories_named(L, 1);
    const uint32_t word = GUEST_U32(categories_va);
    sound_manager_call(va, 1, &word);
}

/* SetEnvironment(reverb) and LoadBank(name) */
static void sound_set_environment(uint32_t L)
{
    const uint32_t reverb = sound_reverb_named(L, 1);
    if (reverb)
        sound_manager_call(GUEST(const SoundManagerMethods, GUEST_U32(GUEST_U32(SOUND_MANAGER_AT_VA)))->set_reverb, 1, &reverb);
}
static void sound_load_bank(uint32_t L)
{
    const uint32_t name = script_hash(L, 1);
    sound_manager_call(GUEST(const SoundManagerMethods, GUEST_U32(GUEST_U32(SOUND_MANAGER_AT_VA)))->load_bank, 1, &name);
}

static void sound_set_mode(uint32_t L)
{
    const uint32_t name = script_hash(L, 1);
    const uint32_t mode = name == SOUND_MODE_1 ? 1u : name == SOUND_MODE_2 ? 2u : 0u;
    if (mode || name == SOUND_MODE_0)
        sound_manager_call(SOUND_MODE_SET_VA, 1, &mode);
}

/* Every sound placed in the world plays once when the listener comes near, or, with a shortest and a longest wait
 * given last, again and again: then it is the cue that is handed on, for a new choice each time. */
static bool sound_waits_given(uint32_t L, int32_t index) { return script_is_number(L, index) && script_is_number(L, index + 1); }

/* AddAmbient(cue, x, y, z, two floats[, waits]) */
static void sound_add_ambient(uint32_t L, uint32_t frame_va)
{
    SoundNativeFrame *f = GUEST(SoundNativeFrame, frame_va);
    const uint32_t cue = sound_cue_named(L, 1);
    if (!cue)
        return;
    script_vector(L, 2, f->point);
    const uint32_t fifth = sound_float_bits(script_number(L, 5)), sixth = sound_float_bits(script_number(L, 6));
    if (sound_waits_given(L, 7)) {
        const uint32_t longest = sound_float_bits(script_number(L, 8)), shortest = sound_float_bits(script_number(L, 7));
        const uint32_t again[6] = { cue, SOUND_FRAME_AT(point), fifth, sixth, shortest, longest };
        sound_places_call(SOUND_PLACE_POINT_AGAIN_VA, 6, again);
    } else {
        const uint32_t once[4] = { sound_cue_pick(cue), SOUND_FRAME_AT(point), fifth, sixth };
        sound_places_call(SOUND_PLACE_POINT_VA, 4, once);
    }
}

/* AddNonPositionalAmbient(cue[, waits]) */
static void sound_add_everywhere(uint32_t L)
{
    const uint32_t cue = sound_cue_named(L, 1);
    if (!cue)
        return;
    if (sound_waits_given(L, 2)) {
        const uint32_t longest = sound_float_bits(script_number(L, 3)), shortest = sound_float_bits(script_number(L, 2));
        const uint32_t again[3] = { cue, shortest, longest };
        sound_places_call(SOUND_PLACE_NONE_AGAIN_VA, 3, again);
    } else {
        const uint32_t picked = sound_cue_pick(cue);
        sound_places_call(SOUND_PLACE_NONE_VA, 1, &picked);
    }
}

/* the matrix from the world to a box of this size, turned about an axis, at a place */
static void sound_box_matrix(uint32_t axis_va, float angle, uint32_t place_va, uint32_t frame_va, uint32_t box_va, uint32_t out_va)
{
    const uint32_t angle_bits = sound_float_bits(angle);
    const uint32_t placement[3] = { place_va, SOUND_FRAME_AT(turn), SOUND_FRAME_AT(size) };
    guest_call(SOUND_TURN_ABOUT_VA, SOUND_FRAME_AT(turn), axis_va, 1, &angle_bits);
    guest_thiscall(SOUND_PLACEMENT_VA, box_va, 3, placement);
    guest_call(SOUND_PLACEMENT_INVERT_VA, out_va, box_va, 0, NULL);
}

/* AddAmbientVolume(cue, axis, angle, place, size[, waits]). The box's size along x is not the ninth argument but
 * whether it is a number: 1 for any box (kept). */
static void sound_add_ambient_box(uint32_t L, uint32_t frame_va)
{
    SoundNativeFrame *f = GUEST(SoundNativeFrame, frame_va);
    const uint32_t cue = sound_cue_named(L, 1), into = SOUND_FRAME_AT(matrix[0]);
    if (!cue)
        return;
    script_vector(L, 2, f->other);
    const float angle = script_number(L, 5);
    script_vector(L, 6, f->point);
    f->size[2] = script_number(L, 11);
    f->size[1] = script_number(L, 10);
    f->size[0] = script_is_number(L, 9) ? 1.0f : 0.0f;
    sound_box_matrix(SOUND_FRAME_AT(other), angle, SOUND_FRAME_AT(point), frame_va, SOUND_FRAME_AT(matrix[1]), into);
    if (sound_waits_given(L, 12)) {
        const uint32_t shortest = sound_float_bits(script_number(L, 12)), longest = sound_float_bits(script_number(L, 13));
        const uint32_t again[4] = { cue, into, shortest, longest };
        sound_places_call(SOUND_PLACE_BOX_AGAIN_VA, 4, again);
    } else {
        const uint32_t once[2] = { sound_cue_pick(cue), into };
        sound_places_call(SOUND_PLACE_BOX_VA, 2, once);
    }
}

/* AddTriggerVolume(axis, angle, place, size[, volume, reverb]): a zone that sounds different inside */
static void sound_add_zone(uint32_t L, uint32_t frame_va)
{
    SoundNativeFrame *f = GUEST(SoundNativeFrame, frame_va);
    script_vector(L, 1, f->point);
    const float angle = script_number(L, 4);
    script_vector(L, 5, f->other);
    script_vector(L, 8, f->size);
    sound_box_matrix(SOUND_FRAME_AT(point), angle, SOUND_FRAME_AT(other), frame_va, SOUND_FRAME_AT(matrix[0]), SOUND_FRAME_AT(matrix[1]));
    const float volume = script_is_number(L, 11) ? script_number(L, 11) : 0.0f;
    const uint32_t reverb = script_is_string(L, 12) ? sound_reverb_named(L, 12) : 0;
    const uint32_t zone[3] = { SOUND_FRAME_AT(matrix[1]), sound_float_bits(volume), reverb };
    sound_places_call(SOUND_PLACE_ZONE_VA, 3, zone);
}

/* returns how many results are on the stack */
static int32_t sound_native(uint32_t L, uint32_t frame_va)
{
    const uint32_t name = script_ask(SCRIPT_BOUND_NAME_VA, L, SCRIPT_TOP);
    script_ask(SCRIPT_POP_VA, L, 1);
    switch (name) {
    case 0xC10DC8D9u: return sound_play(L, frame_va);
    case 0x64EDDD3Bu: return sound_preload(L, frame_va);
    case 0xFF62DA04u: sound_stop(L); return 0;
    case 0x14D6B818u: {                                                      /* IsPlaying(handle) */
        const uint32_t sound = sound_of_script(L);
        script_push_bool(L, sound && GUEST(const SoundHandle, sound)->playing);
        return 1;
    }
    case 0xB9CE55D8u: sound_set_volume(L, frame_va); return 0;
    case 0x2865F6F6u: sound_set_pitch(L); return 0;
    case 0x78191FD4u: sound_get_duration(L); return 1;
    case 0x1D8920A7u: sound_play_unattached(L); return 0;
    case 0x7261AE61u: sound_categories_do(L, SOUND_CATEGORIES_HOLD_VA, SOUND_FRAME_AT(first)); return 0;
    case 0xE9457E12u: sound_categories_do(L, SOUND_CATEGORIES_FREE_VA, SOUND_FRAME_AT(second)); return 0;
    case 0x5D3827B6u: sound_categories_do(L, SOUND_CATEGORIES_STOP_VA, SOUND_FRAME_AT(first)); return 0;
    case 0x454E72B0u: sound_set_volume_category(L, frame_va); return 0;
    case 0x9D36591Eu: sound_set_volume_modifier(L, frame_va); return 0;
    case 0xBEB71F27u: sound_set_environment(L); return 0;
    case 0xC7C383A3u: sound_set_mode(L); return 0;
    case 0xCA762A57u: sound_load_bank(L); return 0;
    case 0x29F2176Bu: sound_add_ambient(L, frame_va); return 0;
    case 0x168031F0u: sound_add_everywhere(L); return 0;
    case 0x1890FA90u: sound_add_ambient_box(L, frame_va); return 0;
    case 0x051E6715u: sound_add_zone(L, frame_va); return 0;
    case 0xC9122A79u: sound_manager_call(SOUND_VOICES_LOG_VA, 0, NULL); return 0;             /* LogVoices */
    default: return 0;
    }
}

/* registers (state in ecx); plain ret; eax = how many results. The frame is laid on a multiple of 16 below the saved
 * ebp, with three registers saved at its foot. Sounds and the interpreter's memory: script_writes_decline. */
void script_glue_sound_native(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(SoundNativeFrame);
    g_esp = frame;
    const int32_t results = sound_native(g_ecx, frame);
    g_esp = entry;
    g_eax = (uint32_t)results;
    guest_return(0);
}

/* ---------------------------------------------------------------- the front end (GUI) and its scripts */
#define GUI_LAYER_AT_VA         0x002583B0u  /* -> the object that stands for the front end, or 0 */
#define GUI_LAYER_VTABLE        0x0023508Cu
#define GUI_NAME_VA             0x00235094u  /* "gui" */
#define NAMED_OBJECT_MAKE_VA    0x000D9510u  /* thiscall (name) */
#define GUI_STATE_NOTE_VA       0x000FBC90u  /* registers: the state */
#define GUI_STATE_DROP_VA       0x000FBCA0u  /* () */
#define GUI_STATE_GET_VA        0x000FBCB0u  /* () -> the state */
#define GUI_TREE_START_VA       0x000FEDC0u  /* () */
#define GUI_TREE_STOP_VA        0x000FEE00u  /* () */
#define GUI_CONTROL_START_VA    0x000FFD70u  /* () */
#define GUI_CONTROL_STOP_VA     0x000FFD90u  /* () */
static const NamedNative k_gui_natives[] = { { 0x0022AD78u, 0x000F85E0u } };      /* Load */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x20]; uint8_t loaded; } GuiLayer;                 /* +0x24 */
_Static_assert(offsetof(GuiLayer, loaded) == 0x24, "GuiLayer layout");
typedef struct { uint32_t destroy; } GuiLayerMethods;                                                     /* +0x00  (free it) */

static uint32_t gui_script_state(void) { return guest_call(GUI_STATE_GET_VA, 0, 0, 0, NULL); }

/* 0x000F8630: start the front end: its object is made in the place kept for it, then the tree of its parts and the
 * controls, and its scripts get the library `gui`. */
static void gui_open(uint32_t L)
{
    const uint32_t layer = GUEST_U32(GUI_LAYER_AT_VA), name = GUI_NAME_VA;
    if (layer) {
        guest_thiscall(NAMED_OBJECT_MAKE_VA, layer, 1, &name);
        GUEST(GuiLayer, layer)->vtable = GUI_LAYER_VTABLE;
        GUEST(GuiLayer, layer)->loaded = 0;
    }
    guest_call(GUI_STATE_NOTE_VA, L, 0, 0, NULL);
    guest_call(GUI_TREE_START_VA, 0, 0, 0, NULL);
    guest_call(GUI_CONTROL_START_VA, 0, 0, 0, NULL);
    const uint32_t state = gui_script_state();
    library_open(state, GUI_NAME_VA);
    library_add(state, k_gui_natives, 1);
    script_pop_one(state);
}

/* registers (state in ecx); plain ret; two saved registers; 0x0005CB60 reads no result */
void script_glue_gui_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    gui_open(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000F86A0: and take it down again, in the opposite order. */
static void gui_close(void)
{
    static const uint32_t keep_memory = 0;
    guest_call(GUI_CONTROL_STOP_VA, 0, 0, 0, NULL);
    guest_call(GUI_TREE_STOP_VA, 0, 0, 0, NULL);
    guest_call(GUI_STATE_DROP_VA, 0, 0, 0, NULL);
    const uint32_t layer = GUEST_U32(GUI_LAYER_AT_VA);
    guest_thiscall(GUEST(const GuiLayerMethods, GUEST(const GuiLayer, layer)->vtable)->destroy, layer, 1, &keep_memory);
}

/* no arguments; plain ret; nothing saved; its caller (0x0005D571) reads no result */
void script_glue_gui_close(void) { gui_close(); guest_return(0); }

/* 0x000F8FB0: call a function a part of the front end has in the scripts, with the arguments on top of the stack
 * and exactly as many results as wanted left on it: those too many are dropped, those missing are nil. */
#define GUI_PART_CALL_VA        0x000F8E50u  /* thiscall (name, index of the first argument, a word it does not use) -> results */

static void gui_part_call(uint32_t self, uint32_t name, uint32_t unused, int32_t arguments, int32_t wanted)
{
    const uint32_t call[3] = { name, (uint32_t)(script_top(gui_script_state()) + 1 - arguments), unused };
    int32_t results = (int32_t)guest_thiscall(GUI_PART_CALL_VA, self, 3, call);
    for (; results > wanted; results--)
        script_pop_one(gui_script_state());
    for (; results < wanted; results++)
        script_push_nil(gui_script_state());
}

/* thiscall (name, unused, arguments, results wanted); ret 0x10; three saved registers; no caller reads a result */
void script_glue_gui_part_call(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    gui_part_call(g_ecx, GUEST_U32(entry + 4u), GUEST_U32(entry + 8u), (int32_t)GUEST_U32(entry + 12u), (int32_t)GUEST_U32(entry + 16u));
    g_esp = entry;
    guest_return(0x10);
}

/* 0x000F9090: construct a part of the front end from its table in the scripts (the class many others build on):
 * its own state, then a part for every table in it that names a `type`; the first maker on the list at 0x002583D0
 * that knows the type makes it. */
#define GUI_PART_BASE_VA        0x000FBEA0u  /* thiscall (name, index of its table, the part it is in) */
#define GUI_PART_SETTING_VA     0x000FBCF0u  /* thiscall (key, name of a part inside, or 0) -> string, or 0 */
#define GUI_PART_VTABLE         0x002350A4u
#define GUI_MAKERS_VA           0x002583D0u  /* a ring of GuiMaker through itself */
#define GUI_TYPE_KEY_VA         0x0022BB04u  /* "type" */
enum { GUI_PART_FLAGS = 0xE1, GUI_PART_NESTED = 0x80 };
typedef struct {
    uint32_t next, prev;
    uint32_t make;               /* +0x08  registers: type, name; (index of the table, the part it is in) -> part or 0 */
} GuiMaker;
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[4];
    uint32_t parent;             /* +0x08  GuiPart *, or 0 */
    uint8_t  unknown_0x0C[0x38];
    IntrusiveList parts;         /* +0x44 */
    uint8_t  unknown_0x58[4];
    uint32_t flags;              /* +0x5C  GUI_PART_... */
    float    unknown_0x60[8];    /* +0x60 */
    float    scale[2];           /* +0x80  1: a guess */
    float    unknown_0x88[2];
    uint32_t unknown_0x90;
    float    unknown_0x94[2];
    uint32_t unknown_0x9C[2];
    float    unknown_0xA4[2];
    uint32_t unknown_0xAC;
} GuiPart;
_Static_assert(offsetof(GuiPart, parts) == 0x44, "GuiPart layout");
_Static_assert(offsetof(GuiPart, flags) == 0x5C, "GuiPart layout");
_Static_assert(offsetof(GuiPart, scale) == 0x80, "GuiPart layout");
_Static_assert(sizeof(GuiPart) == 0xB0, "GuiPart layout");
/* the arguments, two of which the original goes on using as locals */
typedef struct { uint32_t name_then_type; int32_t table; uint32_t parent_then_index; } GuiPartArguments;

static uint32_t gui_part_make(uint32_t self, uint32_t type, int32_t name_index, int32_t table_index)
{
    const uint32_t arguments[2] = { (uint32_t)table_index, self };
    for (uint32_t at = GUEST_U32(GUI_MAKERS_VA); at != GUI_MAKERS_VA; at = GUEST(const GuiMaker, at)->next) {
        const uint32_t name = script_string(gui_script_state(), name_index);
        const uint32_t part = guest_call(GUEST(const GuiMaker, at)->make, type, name, 2, arguments);
        if (part)
            return part;
    }
    return 0;
}

/* the key and the value of an entry of the table are the last two on the stack */
static void gui_part_entry(uint32_t self, GuiPartArguments *a)
{
    const int32_t value = script_top(gui_script_state()), key = value - 1;
    a->parent_then_index = (uint32_t)value;
    if (!script_test(SCRIPT_IS_TABLE_VA, gui_script_state(), value) || !script_is_string(gui_script_state(), key))
        return;
    const uint32_t setting[2] = { GUI_TYPE_KEY_VA, script_string(gui_script_state(), key) };
    const uint32_t type = guest_thiscall(GUI_PART_SETTING_VA, self, 2, setting);
    if (!type)
        return;
    a->name_then_type = name_hash(type);
    const uint32_t part = gui_part_make(self, a->name_then_type, key, value);
    if (part)
        intrusive_append(self + (uint32_t)offsetof(GuiPart, parts), part);
}

static uint32_t gui_part_construct(uint32_t self, uint32_t arguments_va)
{
    GuiPart *part = GUEST(GuiPart, self);
    GuiPartArguments *a = GUEST(GuiPartArguments, arguments_va);

    guest_thiscall(GUI_PART_BASE_VA, self, 3, GUEST(const uint32_t, arguments_va));
    part->vtable = GUI_PART_VTABLE;
    part->flags = GUI_PART_FLAGS;
    memset(part->unknown_0x60, 0, sizeof *part - offsetof(GuiPart, unknown_0x60));
    part->scale[0] = part->scale[1] = 1.0f;
    if (part->parent && !GUEST(const GuiPart, part->parent)->parent)
        part->flags &= ~(uint32_t)GUI_PART_NESTED;

    script_push_nil(gui_script_state());
    while (script_ask(SCRIPT_NEXT_VA, gui_script_state(), a->table)) {
        gui_part_entry(self, a);
        script_pop_one(gui_script_state());
    }
    return self;
}

/* thiscall (name, index of its table, the part it is in); ret 0xC; eax = this; four saved registers */
void script_glue_gui_part_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    g_eax = gui_part_construct(g_ecx, entry + 4u);
    g_esp = entry;
    guest_return(0xC);
}


/* 0x00069950: a script gives one of six ranks (its first argument, from 1; the last takes any above) up to five records
 * of 56 bytes, a table each in the table that is its second argument. What the rank had goes; an entry that cannot be
 * read is passed over. If that rank is the one chosen now, none is any more. */
#define RANK_RECORDS_ERASE_VA  0x000678B0u   /* thiscall on the list (first, last): inline_array56_erase */
#define RANK_RECORD_INIT_VA    0x00067450u   /* thiscall (): init_67450 */
#define RANK_RECORD_READ_VA    0x00069810u   /* thiscall on the owner (state, record out); al: it was one */
#define RANK_RECORD_APPEND_VA  0x00069660u   /* thiscall on the list (place out, place, record): vector56_append */
enum { RANKS = 6, RANK_RECORDS = 5, RANK_RECORD_BYTES = 0x38, NO_RANK_CHOSEN = -1 };
typedef struct { int32_t count; uint8_t record[RANK_RECORDS][RANK_RECORD_BYTES]; } RankRecords;
typedef struct {
    uint8_t     unknown_0x000[8];
    RankRecords rank[RANKS];     /* +0x008 */
    uint8_t     unknown_0x6B0[0x29C];
    int32_t     chosen;          /* +0x94C  from 1 */
} RankedRecords;
_Static_assert(sizeof(RankRecords) == 0x11C, "RankRecords size");
_Static_assert(offsetof(RankedRecords, chosen) == 0x94C, "RankedRecords layout");

static uint32_t rank_records_end(uint32_t list_va)
{
    return list_va + (uint32_t)offsetof(RankRecords, record)
         + (uint32_t)GUEST(const RankRecords, list_va)->count * RANK_RECORD_BYTES;
}

static int32_t rank_from_script(uint32_t L)
{
    const int32_t rank = script_integer(L, 1) - 1;
    if (rank <= 0)
        return 0;
    return rank > RANKS - 1 ? RANKS - 1 : rank;
}

static void rank_record_take(uint32_t self, uint32_t list_va, uint32_t L, uint32_t record_va, uint32_t place_va)
{
    const uint32_t read[2] = { L, record_va };
    guest_thiscall(RANK_RECORD_INIT_VA, record_va, 0, NULL);
    if (GUEST(const RankRecords, list_va)->count == RANK_RECORDS
        || !(guest_thiscall(RANK_RECORD_READ_VA, self, 2, read) & 0xFFu))
        return;
    const uint32_t append[3] = { place_va, rank_records_end(list_va), record_va };
    guest_thiscall(RANK_RECORD_APPEND_VA, list_va, 3, append);
}

static void ranked_records_set(uint32_t self, uint32_t L, uint32_t record_va, uint32_t place_va)
{
    if (!script_is_number(L, 1) || !script_test(SCRIPT_IS_TABLE_VA, L, 2))
        return;
    const int32_t rank = rank_from_script(L);
    const uint32_t list_va = self + (uint32_t)offsetof(RankedRecords, rank) + (uint32_t)rank * (uint32_t)sizeof(RankRecords);
    const uint32_t all[2] = { list_va + (uint32_t)offsetof(RankRecords, record), rank_records_end(list_va) };
    guest_thiscall(RANK_RECORDS_ERASE_VA, list_va, 2, all);
    script_push_nil(L);
    while (script_next(L, 2)) {
        if (script_test(SCRIPT_IS_TABLE_VA, L, script_top(L)))
            rank_record_take(self, list_va, L, record_va, place_va);
        script_pop_one(L);
    }
    if (GUEST(const RankedRecords, self)->chosen == rank + 1)
        GUEST(RankedRecords, self)->chosen = NO_RANK_CHOSEN;
}

/* thiscall (state), ret 4; a record in the frame, four saved registers; the argument's place takes where a record went
 * (kept). The one caller reads no result. The script's stack is written: script_writes_decline. */
void script_glue_ranked_records_set(void)
{
    const uint32_t entry = g_esp, L = guest_arg(0);
    g_esp = entry - RANK_RECORD_BYTES - 16u;
    ranked_records_set(g_ecx, L, entry - RANK_RECORD_BYTES, entry + 4u);
    g_esp = entry;
    guest_return(4);
}
