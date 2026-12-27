/*
 * The GUI script's side of the game: the functions it calls (screen, controllers), the tweens it
 * starts, and the widgets and widget nodes it drives.
 *
 * Readable versions of retail routines (see docs/readable-c-plan.md). Each routine: a readable
 * function on typed structs, a glue that moves arguments and register residue, and the list of
 * guest memory it may write.
 */
#include "readable.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

int widgets_writes_decline(GuestRange *out, int max);
/* for routines that make, destroy or call out to anything: they are watched, not predicted */
int widgets_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* ---------------------------------------------------- the script's stack */

/* The interpreter is stock Lua 4.0: a stack of tagged slots. */
typedef struct {
    uint32_t top;                /* +0x00  the first free slot */
    uint32_t unknown_0x04;
    uint32_t end;                /* +0x08  the last slot; a push there grows the stack */
    uint32_t unknown_0x0C;
    uint32_t base;               /* +0x10  the running function's slot 1 */
} ScriptState;
_Static_assert(offsetof(ScriptState, base) == 0x10, "ScriptState layout");
enum { SCRIPT_TAG_NIL = 1, SCRIPT_TAG_NUMBER = 2, SCRIPT_TAG_STRING = 3 };
typedef struct { int32_t tag; uint32_t value; } ScriptSlot;
#define SCRIPT_STRING_TEXT 0x14u             /* a string's characters follow its header */

#define GUI_SCRIPT_VA        0x000FBCB0u     /* () -> the GUI's ScriptState * */
#define GUI_SCRIPT_GLOBAL_VA 0x00285DA4u     /* the same, read directly */
#define SCRIPT_IS_NUMBER_VA  0x00139430u     /* thiscall (index) -> al */
#define SCRIPT_IS_STRING_VA  0x00139410u
#define SCRIPT_NUMBER_VA     0x00139510u     /* thiscall (index) -> ST0; an error when it is none */
#define SCRIPT_INTEGER_VA    0x001394F0u     /* thiscall (index) -> eax */
#define SCRIPT_STRING_VA     0x00139520u     /* thiscall (index) -> text */
#define SCRIPT_PUSH_INT_VA   0x00139100u     /* thiscall (int) */
#define SCRIPT_PUSH_FLOAT_VA 0x00139120u     /* thiscall (float) */
#define SCRIPT_PUSH_BOOL_VA  0x001390D0u     /* thiscall (bool): 1 or nil */
#define SCRIPT_PUSH_REF_VA   0x001391E0u     /* thiscall (reference) -> 0 when it is none */
#define STRING_CRC_VA        0x000D54A0u     /* fastcall (text, seed) */

static uint32_t gui_script(void) { return guest_call(GUI_SCRIPT_VA, 0, 0, 0, NULL); }

static bool script_is_number(uint32_t script, uint32_t index)
{
    return (guest_thiscall(SCRIPT_IS_NUMBER_VA, script, 1, &index) & 0xFFu) != 0;
}

static double script_number(uint32_t script, uint32_t index)
{
    guest_thiscall(SCRIPT_NUMBER_VA, script, 1, &index);
    return guest_pop_st0();
}

static uint32_t script_integer(uint32_t script, uint32_t index)
{
    return guest_thiscall(SCRIPT_INTEGER_VA, script, 1, &index);
}

/* the CRC of the name at `index` */
static uint32_t script_name(uint32_t script, uint32_t index)
{
    return guest_call(STRING_CRC_VA, guest_thiscall(SCRIPT_STRING_VA, script, 1, &index), 0, 0, NULL);
}

static void script_push_float(uint32_t script, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, 4);
    guest_thiscall(SCRIPT_PUSH_FLOAT_VA, script, 1, &bits);
}

/* -- for the write lists -- */

/* The slot of a stack index, or 0: negative counts from the top. */
static uint32_t script_slot(uint32_t script, uint32_t index)
{
    const ScriptState *s = GUEST(const ScriptState, script);
    const uint32_t slot = s->base + index * (uint32_t)sizeof(ScriptSlot) - (uint32_t)sizeof(ScriptSlot);
    if ((int32_t)index < 0)
        return s->top + index * (uint32_t)sizeof(ScriptSlot);
    return slot < s->top ? slot : 0;
}

/* Reading a number may turn a string into one, in place. */
static int script_numbers_writes(GuestRange *out, int max, int n, uint32_t script, uint32_t index, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t slot = script_slot(script, index + i);
        if (slot)
            n = add_write_range(out, max, n, slot, sizeof(ScriptSlot));
    }
    return n;
}

/* `count` pushes: the slots and the top. The interpreter reallocates the stack at its end. */
static int script_pushes_writes(GuestRange *out, int max, int n, uint32_t script, uint32_t count)
{
    const ScriptState *s = GUEST(const ScriptState, script);
    const uint32_t bytes = count * (uint32_t)sizeof(ScriptSlot);
    if (n < 0 || s->end - s->top < bytes)
        return -1;
    n = add_write_range(out, max, n, script + (uint32_t)offsetof(ScriptState, top), 4);
    return add_write_range(out, max, n, s->top, bytes);
}

/* The whole number in a slot, as the routine is about to read it; false when the slot holds
 * anything but a number, which a write list does not follow. */
static bool script_peek_integer(uint32_t script, uint32_t index, uint32_t *value)
{
    const uint32_t slot = script_slot(script, index);
    float number;
    if (!slot || GUEST(const ScriptSlot, slot)->tag != SCRIPT_TAG_NUMBER)
        return false;
    memcpy(&number, &GUEST(const ScriptSlot, slot)->value, 4);
    if (!(number > -2147483648.0f && number < 2147483648.0f))
        return false;
    *value = (uint32_t)(int32_t)number;
    return true;
}

/* The CRC of the name in a slot, as 0x000D54A0 will make it (strcrc.c). */
#define CRC_TABLE_VA     0x002504A8u
#define CRC_LOWERCASE_VA 0x002508A8u
static bool script_peek_name(uint32_t script, uint32_t index, uint32_t *crc)
{
    const uint32_t slot = script_slot(script, index);
    if (!slot || GUEST(const ScriptSlot, slot)->tag != SCRIPT_TAG_STRING)
        return false;
    const uint32_t *table = GUEST(const uint32_t, CRC_TABLE_VA);
    const uint8_t *lowercase = GUEST(const uint8_t, CRC_LOWERCASE_VA);
    const char *text = GUEST(const char, GUEST(const ScriptSlot, slot)->value + SCRIPT_STRING_TEXT);
    uint32_t c = ~0u;
    for (; *text; text++)
        c = c << 8 ^ table[lowercase[(int8_t)*text] ^ c >> 24];
    *crc = ~c;
    return true;
}

/* 0x000F8710: the number at `index` of the GUI script's stack, or `usual` when it was left out. */
static double gui_number_or(uint32_t index, float usual, float *result)
{
    if (script_is_number(gui_script(), index))
        return script_number(gui_script(), index);
    *result = usual;                     /* kept in the first argument's place on the way out */
    return *result;
}

/* (index, usual); ret 8; the number is the x87 result */
void widgets_glue_gui_number_or(void)
{
    const uint32_t entry = g_esp, index = guest_arg(0);
    g_esp = entry - 4u;
    const double number = gui_number_or(index, *GUEST(const float, entry + 8u), GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(8);
    guest_return_st0(number);
}

int widgets_writes_gui_number_or(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_esp + 4u, 4);
    return script_numbers_writes(out, max, n, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), guest_arg(0), 1);
}

/* 0x000F8750: the three numbers from `index` on, as a position. */
static void gui_position(uint32_t index, float position[3])
{
    for (uint32_t i = 0; i < 3; i++)
        position[i] = (float)script_number(gui_script(), index + i);
}

/* (position *, index); ret 8; the caller reads no result */
void widgets_glue_gui_position(void)
{
    const uint32_t entry = g_esp, position = guest_arg(0), index = guest_arg(1);
    g_esp = entry - 8u;
    gui_position(index, GUEST(float, position));
    g_esp = entry;
    guest_return(8);
}

int widgets_writes_gui_position(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, guest_arg(0), 3 * sizeof(float));
    return script_numbers_writes(out, max, n, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), guest_arg(1), 3);
}

/* 0x000F8800: the four numbers from `index` on, as a colour: the script gives red, green and blue
 * out of 255, alpha out of 1. */
#define COLOUR_STEP_VA 0x002342B4u           /* 1 / 255 */

static void gui_colour(uint32_t index, float colour[4])
{
    for (uint32_t i = 0; i < 3; i++)
        colour[i] = (float)x87_mul(script_number(gui_script(), index + i), *GUEST(const float, COLOUR_STEP_VA));
    colour[3] = (float)script_number(gui_script(), index + 3u);
}

/* (colour *, index); ret 8; the callers read no result */
void widgets_glue_gui_colour(void)
{
    const uint32_t entry = g_esp, colour = guest_arg(0), index = guest_arg(1);
    g_esp = entry - 8u;
    gui_colour(index, GUEST(float, colour));
    g_esp = entry;
    guest_return(8);
}

int widgets_writes_gui_colour(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, guest_arg(0), 4 * sizeof(float));
    return script_numbers_writes(out, max, n, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), guest_arg(1), 4);
}

/* --------------------------------------------------------------- tweens */

/* A value on its way along a curve. */
typedef struct {
    uint32_t curve;              /* +0x00  the curve's function, 0: at rest */
    float    rate;               /* +0x04  1 / seconds */
    float    time;               /* +0x08  0 .. 1 */
    uint32_t repeat;             /* +0x0C  how often it goes there and back; the script's number */
} Tween;
_Static_assert(sizeof(Tween) == 0x10, "Tween layout");
/* Two tables of curves by name, 0x10 apart: eases first, then the waves. */
#define CURVE_TABLES_VA   0x00258424u
#define CURVE_WAVES       0x10u
#define HASH_FIND_VA      0x0010E290u        /* thiscall (entry **, key *) */
#define HASH_NONE         0xA00FA00Fu
#define TWEEN_SECONDS_VA  0x00225C3Cu        /* 0.5 */
enum { TWEEN_REPEAT = 2 };
typedef struct { uint32_t key, value; } HashEntry;
typedef struct { uint32_t key, entry; } CurveLookup;    /* on the stack: the name, and what was found */
/* the arguments; the seconds are kept in the index's place on the way through the x87 */
typedef struct { uint32_t script; union { uint32_t index; float seconds; } at; } TweenSlots;

static void tween_start(Tween *tween, uint32_t name_va, uint32_t table_va, uint32_t lookup_va, TweenSlots *arg)
{
    CurveLookup *lookup = GUEST(CurveLookup, lookup_va);
    lookup->key = guest_call(STRING_CRC_VA, name_va, 0, 0, NULL);
    const uint32_t find[2] = { lookup_va + (uint32_t)offsetof(CurveLookup, entry), lookup_va };
    guest_thiscall(HASH_FIND_VA, table_va, 2, find);
    if (lookup->entry == HASH_NONE)
        return;
    const uint32_t curve = GUEST(const HashEntry, lookup->entry)->value;
    if (!curve)
        return;
    const uint32_t script = arg->script, index = arg->at.index;
    const uint32_t repeat = script_is_number(script, index + 1u) ? script_integer(script, index + 1u) : TWEEN_REPEAT;
    float seconds = *GUEST(const float, TWEEN_SECONDS_VA);
    if (script_is_number(script, index))
        seconds = arg->at.seconds = (float)script_number(script, index);
    *tween = (Tween){ .curve = curve, .rate = 1.0f / seconds, .time = 0.0f, .repeat = repeat };
}

/* registers: the tween, the curve's name; stack (script, index, unused); ret 0xC; no result.
 * 0x000FC6D0 looks among the eases, 0x000FC7A0 among the waves. */
void widgets_glue_tween_ease(void)
{
    const uint32_t entry = g_esp, name = g_edx, lookup = entry - (uint32_t)sizeof(CurveLookup);
    Tween *tween = GUEST(Tween, g_ecx);
    g_esp = lookup - 4u;
    tween_start(tween, name, GUEST_U32(CURVE_TABLES_VA), lookup, GUEST(TweenSlots, entry + 4u));
    g_esp = entry;
    guest_return(12);
}

void widgets_glue_tween_wave(void)
{
    const uint32_t entry = g_esp, name = g_edx, lookup = entry - (uint32_t)sizeof(CurveLookup);
    Tween *tween = GUEST(Tween, g_ecx);
    g_esp = lookup - 4u;
    tween_start(tween, name, GUEST_U32(CURVE_TABLES_VA) + CURVE_WAVES, lookup, GUEST(TweenSlots, entry + 4u));
    g_esp = entry;
    guest_return(12);
}

int widgets_writes_tween_start(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Tween));
    n = add_write_range(out, max, n, g_esp + 8u, 4);
    return script_numbers_writes(out, max, n, guest_arg(0), guest_arg(1), 2);
}

/* ------------------------------------------- script functions: the screen */

#define SHARED_CAMERA_VA 0x00250E60u
typedef struct { uint8_t unknown_0x000[0x228]; int32_t width, height; } ScreenOf;   /* +0x228  pixels */
_Static_assert(offsetof(ScreenOf, height) == 0x22C, "ScreenOf layout");
#define SAFE_AREA_X_VA   0x00258468u         /* the part of the screen a television surely shows */
#define SAFE_AREA_Y_VA   0x0025846Cu

/* A script function gets its ScriptState in ecx and gives the number of its results. */

/* 0x000FE7C0: GetScreenSize() -> width, height. */
static uint32_t script_screen_size(uint32_t script)
{
    const ScreenOf screen = *GUEST(const ScreenOf, GUEST_U32(SHARED_CAMERA_VA));
    guest_thiscall(SCRIPT_PUSH_INT_VA, script, 1, (const uint32_t *)&screen.width);
    guest_thiscall(SCRIPT_PUSH_INT_VA, script, 1, (const uint32_t *)&screen.height);
    return 2;
}

/* 0x000FE810: GetScreenSizeY() -> height. */
static uint32_t script_screen_height(uint32_t script)
{
    const uint32_t height = (uint32_t)GUEST(const ScreenOf, GUEST_U32(SHARED_CAMERA_VA))->height;
    guest_thiscall(SCRIPT_PUSH_INT_VA, script, 1, &height);
    return 1;
}

/* 0x000FE830: GetSafeArea() -> x, y. */
static uint32_t script_safe_area(uint32_t script)
{
    guest_thiscall(SCRIPT_PUSH_FLOAT_VA, script, 1, GUEST(const uint32_t, SAFE_AREA_X_VA));
    guest_thiscall(SCRIPT_PUSH_FLOAT_VA, script, 1, GUEST(const uint32_t, SAFE_AREA_Y_VA));
    return 2;
}

/* 0x000FE860: GetSafeAreaX() -> x. */
static uint32_t script_safe_area_x(uint32_t script)
{
    guest_thiscall(SCRIPT_PUSH_FLOAT_VA, script, 1, GUEST(const uint32_t, SAFE_AREA_X_VA));
    return 1;
}

/* Their glues: ecx = the state, no stack arguments, plain ret, eax = the number of results. */
void widgets_glue_script_screen_size(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = script_screen_size(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void widgets_glue_script_screen_height(void)
{
    const uint32_t entry = g_esp;
    g_eax = script_screen_height(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void widgets_glue_script_safe_area(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = script_safe_area(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void widgets_glue_script_safe_area_x(void)
{
    const uint32_t entry = g_esp;
    g_eax = script_safe_area_x(g_ecx);
    g_esp = entry;
    guest_return(0);
}


int widgets_writes_one_push(GuestRange *out, int max) { return script_pushes_writes(out, max, 0, g_ecx, 1); }
int widgets_writes_two_pushes(GuestRange *out, int max) { return script_pushes_writes(out, max, 0, g_ecx, 2); }

/* -------------------------------------- script functions: the controllers */

/* The script counts controllers from 1. What each button, stick or trigger is called is a number
 * the controllers' module gives the script (0x00100C70). */
enum { CONTROLLERS = 4, CONTROLLER_BUTTONS = 16, CONTROLLER_AXES = 4, CONTROLLER_MOTORS = 2 };
#define CONTROLLER_RECORD_VA       0x000FF250u   /* thiscall-less, ecx = index -> the record */
#define CONTROLLER_CONNECTED_VA    0x000FF110u   /* thiscall () -> al */
#define CONTROLLER_BUTTON_VA       0x000FF160u   /* thiscall (button) -> ST0 */
#define CONTROLLER_AXIS_VA         0x000FF180u   /* thiscall (axis) -> ST0 */
#define CONTROLLER_MOTOR_SET_VA    0x000FF1E0u   /* thiscall (motor, float) */
#define CONTROLLER_QUIET_SET_VA    0x000FF220u   /* thiscall (button, float) */
#define CONTROLLER_NUMBER_VA       0x000FF100u   /* thiscall () -> its index */
#define ACCESS_CONTROLLER_VA       0x000FEF00u   /* thiscall-less, ecx = name's CRC -> the record or 0 */
#define ACCESS_CLEAR_VA            0x000FEF30u   /* ecx = name's CRC */
#define ACCESS_SET_VA              0x000FEFD0u   /* fastcall (name's CRC, index) */

static bool is_controller(uint32_t number) { return number != 0 && number <= CONTROLLERS; }

static uint32_t controller_record(uint32_t number)
{
    return guest_thiscall(CONTROLLER_RECORD_VA, number - 1u, 0, NULL);
}

/* 0x001009B0: GetConnected(controller) -> is it plugged in? */
static uint32_t script_controller_connected(uint32_t script)
{
    uint32_t connected = 0;
    if (is_controller(script_integer(script, 1)))
        connected = guest_thiscall(CONTROLLER_CONNECTED_VA, controller_record(script_integer(script, 1)), 0, NULL)
            & 0xFFu;
    guest_thiscall(SCRIPT_PUSH_BOOL_VA, script, 1, &connected);
    return 1;
}

/* 0x00100A60, 0x00100AC0: how far one of a controller's inputs is pushed; 0 for one it has not. */
static uint32_t script_controller_input(uint32_t script, uint32_t inputs, uint32_t read_va)
{
    float pushed = 0.0f;
    if (is_controller(script_integer(script, 1))) {
        const uint32_t input = script_integer(script, 2);
        if (input < inputs) {
            guest_thiscall(read_va, controller_record(script_integer(script, 1)), 1, &input);
            pushed = (float)guest_pop_st0();
        }
    }
    script_push_float(script, pushed);
    return 1;
}

/* 0x00100A60: GetAnalog(controller, button) -> 0 .. 1 */
static uint32_t script_controller_button(uint32_t script)
{
    return script_controller_input(script, CONTROLLER_BUTTONS, CONTROLLER_BUTTON_VA);
}

/* 0x00100AC0: GetAxis(controller, axis) -> -1 .. 1 */
static uint32_t script_controller_axis(uint32_t script)
{
    return script_controller_input(script, CONTROLLER_AXES, CONTROLLER_AXIS_VA);
}

/* 0x00100B20: SetMotor(controller, motor, strength) */
static uint32_t script_controller_motor(uint32_t script)
{
    if (!is_controller(script_integer(script, 1)))
        return 0;
    const uint32_t motor = script_integer(script, 2);
    if (motor < CONTROLLER_MOTORS) {
        const uint32_t number = script_integer(script, 1);
        const float strength = (float)script_number(script, 3);
        uint32_t set[2] = { motor };
        memcpy(&set[1], &strength, 4);
        guest_thiscall(CONTROLLER_MOTOR_SET_VA, controller_record(number), 2, set);
    }
    return 0;
}

/* 0x00100C10: SetEventDisableTime(controller, button, seconds): the button gives no events so long */
static uint32_t script_controller_quiet(uint32_t script)
{
    if (!is_controller(script_integer(script, 1)))
        return 0;
    const uint32_t button = script_integer(script, 2);
    const float seconds = (float)script_number(script, 3);
    if (button < CONTROLLER_BUTTONS) {
        uint32_t set[2] = { button };
        memcpy(&set[1], &seconds, 4);
        guest_thiscall(CONTROLLER_QUIET_SET_VA, controller_record(script_integer(script, 1)), 2, set);
    }
    return 0;
}

/* 0x00100940: ClearAccess(name): no controller answers to this name any more */
static uint32_t script_access_clear(uint32_t script)
{
    guest_thiscall(ACCESS_CLEAR_VA, script_name(script, 1), 0, NULL);
    return 0;
}

/* 0x00100B80: SetAccess(name, controller): the controller answers to this name */
static uint32_t script_access_set(uint32_t script)
{
    if (script_is_number(script, 2) && is_controller(script_integer(script, 2))) {
        const uint32_t index = script_integer(script, 2) - 1u;
        guest_call(ACCESS_SET_VA, script_name(script, 1), index, 0, NULL);
    }
    return 0;
}

/* 0x00100BD0: GetAccess(name) -> the controller that answers to it, or no result */
static uint32_t script_access_get(uint32_t script)
{
    const uint32_t record = guest_thiscall(ACCESS_CONTROLLER_VA, script_name(script, 1), 0, NULL);
    if (!record)
        return 0;
    const uint32_t number = guest_thiscall(CONTROLLER_NUMBER_VA, record, 0, NULL) + 1u;
    guest_thiscall(SCRIPT_PUSH_INT_VA, script, 1, &number);
    return 1;
}

void widgets_glue_script_controller_connected(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = script_controller_connected(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void widgets_glue_script_controller_button(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = script_controller_button(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void widgets_glue_script_controller_axis(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = script_controller_axis(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void widgets_glue_script_controller_motor(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = script_controller_motor(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void widgets_glue_script_controller_quiet(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    g_eax = script_controller_quiet(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void widgets_glue_script_access_clear(void)
{
    const uint32_t entry = g_esp;
    g_eax = script_access_clear(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void widgets_glue_script_access_set(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = script_access_set(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void widgets_glue_script_access_get(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = script_access_get(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* The parts of a controller's record these write (records.c has the whole). A record begins with its
 * own index, and the setters go by that. */
#define CONTROLLER_RECORDS_VA 0x00258544u
enum { CONTROLLER_RECORD_BYTES = 0x248, CONTROLLER_ROW_BYTES = 20, CONTROLLER_QUIET_AT = 0x18,
       CONTROLLER_LIVE_AT = 4, CONTROLLER_MOTORS_AT = 0x1F8, CONTROLLER_DIRTY_AT = 0x246 };

static uint32_t controller_record_peek(uint32_t index)
{
    return GUEST_U32(CONTROLLER_RECORDS_VA) + index * CONTROLLER_RECORD_BYTES;
}

int widgets_writes_script_controller_read(GuestRange *out, int max)
{
    return script_pushes_writes(out, max, script_numbers_writes(out, max, 0, g_ecx, 1, 2), g_ecx, 1);
}

int widgets_writes_script_controller_motor(GuestRange *out, int max)
{
    uint32_t number, motor;
    int n = script_numbers_writes(out, max, 0, g_ecx, 1, 3);
    if (!script_peek_integer(g_ecx, 1, &number) || !script_peek_integer(g_ecx, 2, &motor))
        return -1;
    if (!is_controller(number) || motor >= CONTROLLER_MOTORS)
        return n;
    const uint32_t record = controller_record_peek(number - 1u);
    if (!*GUEST(const uint8_t, record + CONTROLLER_LIVE_AT))
        return n;
    const uint32_t own = controller_record_peek(GUEST_U32(record));
    n = add_write_range(out, max, n, own + CONTROLLER_MOTORS_AT + motor * 4u, 4);
    return add_write_range(out, max, n, own + CONTROLLER_DIRTY_AT, 1);
}

int widgets_writes_script_controller_quiet(GuestRange *out, int max)
{
    uint32_t number, button;
    const int n = script_numbers_writes(out, max, 0, g_ecx, 1, 3);
    if (!script_peek_integer(g_ecx, 1, &number) || !script_peek_integer(g_ecx, 2, &button))
        return -1;
    if (!is_controller(number) || button >= CONTROLLER_BUTTONS)
        return n;
    const uint32_t own = controller_record_peek(GUEST_U32(controller_record_peek(number - 1u)));
    return add_write_range(out, max, n, own + CONTROLLER_QUIET_AT + button * CONTROLLER_ROW_BYTES, 4);
}

int records_writes_retire_record_node(GuestRange *out, int max);    /* 0x000FEF30, ecx = the name */
int records_writes_record_use_register(GuestRange *out, int max);   /* 0x000FEFD0, ecx, edx = the index */

int widgets_writes_script_access_clear(GuestRange *out, int max)
{
    const uint32_t script = g_ecx;
    uint32_t name;
    if (!script_peek_name(script, 1, &name))
        return -1;
    g_ecx = name;                        /* the list's one is asked as it will be called */
    const int n = records_writes_retire_record_node(out, max);
    g_ecx = script;
    return n;
}

int widgets_writes_script_access_set(GuestRange *out, int max)
{
    const uint32_t script = g_ecx, edx = g_edx, slot = script_slot(script, 2);
    uint32_t name, number;
    if (!slot || GUEST(const ScriptSlot, slot)->tag == SCRIPT_TAG_NIL)
        return 0;
    if (!script_peek_name(script, 1, &name) || !script_peek_integer(script, 2, &number))
        return -1;
    if (!is_controller(number))
        return 0;
    g_ecx = name;                        /* as above */
    g_edx = number - 1u;
    const int n = records_writes_record_use_register(out, max);
    g_ecx = script;
    g_edx = edx;
    return n;
}

int widgets_writes_script_access_get(GuestRange *out, int max)
{
    const uint32_t slot = script_slot(g_ecx, 1);
    if (!slot || GUEST(const ScriptSlot, slot)->tag != SCRIPT_TAG_STRING)
        return -1;                       /* a number would be made a string of */
    return script_pushes_writes(out, max, 0, g_ecx, 1);
}

/* ------------------------------------------------------------- widgets */

#define SCRIPT_IS_FUNCTION_VA 0x001393F0u    /* thiscall (index) -> al */
#define SCRIPT_IS_TABLE_VA    0x00139450u
#define SCRIPT_DEPTH_VA       0x001390A0u    /* thiscall () -> how many slots the function uses */
#define SCRIPT_PUSH_COPY_VA   0x001390B0u    /* thiscall (index) */
#define SCRIPT_REMOVE_VA      0x001390C0u    /* thiscall (index) */
#define SCRIPT_CALL_VA        0x00139210u    /* thiscall (arguments, results) */
#define SCRIPT_KEEP_VA        0x00139200u    /* thiscall (lock) -> a reference to the top value, taken off */
#define SCRIPT_PUSH_FIELD_VA  0x001392A0u    /* thiscall (table's index, name) */
#define SCRIPT_DROP_VA        0x001392C0u    /* thiscall () */
#define SCRIPT_FIELD_TEXT_VA  0x00139620u    /* thiscall (name, usual) -> text, of the table on top */
#define SCRIPT_PUSH_PATH_VA   0x00139870u    /* thiscall ("a.b.c"): the table there, over the one on top */
enum { SCRIPT_ALL_RESULTS = -1 };
#define NO_REFERENCE 0xFFFFFFFFu

typedef struct { uint32_t next, prev; } WidgetLink;
/* A list whose links lie inside its members, at an offset. */
typedef struct { WidgetLink ends; uint32_t unknown_0x08, link_at, count; } ChildList;
#define NAME_ROOM 32
/* What every part of the GUI begins with: a thing the script knows as a table. */
typedef struct {
    uint32_t   vtable;           /* +0x00 */
    uint8_t    unknown_0x04, pad_0x05[3];
    uint32_t   owner;            /* +0x08 */
    char       name[NAME_ROOM];  /* +0x0C */
    uint32_t   name_crc;         /* +0x2C */
    uint32_t   table;            /* +0x30  reference to its table in the script */
    uint32_t   handler;          /* +0x34  reference to the table's "Handler" */
    WidgetLink place;            /* +0x38  its link in the owner's list */
    uint32_t   listed;           /* +0x40 */
    ChildList  children;         /* +0x44 */
    uint32_t   unknown_0x58;
} Widget;
_Static_assert(offsetof(Widget, name_crc) == 0x2C, "Widget layout");
_Static_assert(offsetof(Widget, children) == 0x44, "Widget layout");
_Static_assert(offsetof(Widget, unknown_0x58) == 0x58, "Widget layout");
#define WIDGET_BASE_VTABLE   0x00235104u
#define HANDLER_WORD_VA      0x002350F8u     /* "Handler" */
#define TEXT_COPY_BOUNDED_VA 0x000D52A0u     /* fastcall (to, from; room) */

/* 0x000FBCC0: put a widget's handler on the script's stack; whether it has one. */
static bool widget_handler_push(const Widget *widget)
{
    return widget->handler != NO_REFERENCE
        && guest_thiscall(SCRIPT_PUSH_REF_VA, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), 1, &widget->handler) != 0;
}

/* thiscall; plain ret; eax = 1 or 0 */
void widgets_glue_widget_handler_push(void)
{
    g_eax = widget_handler_push(GUEST(const Widget, g_ecx));
    guest_return(0);
}

int widgets_writes_widget_handler_push(GuestRange *out, int max)
{
    if (GUEST(const Widget, g_ecx)->handler == NO_REFERENCE)
        return 0;
    return script_pushes_writes(out, max, 0, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), 1);
}

/* 0x000FBCF0: a text field of a widget's table, or of a table inside it; 0 when there is none. */
static uint32_t widget_table_text(const Widget *widget, uint32_t field_va, uint32_t path_va)
{
    guest_thiscall(SCRIPT_PUSH_REF_VA, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), 1, &widget->table);
    if (path_va)
        guest_thiscall(SCRIPT_PUSH_PATH_VA, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), 1, &path_va);
    const uint32_t script = GUEST_U32(GUI_SCRIPT_GLOBAL_VA);
    const uint32_t top = guest_thiscall(SCRIPT_DEPTH_VA, script, 0, NULL);
    uint32_t text = 0;
    if (guest_thiscall(SCRIPT_IS_TABLE_VA, script, 1, &top) & 0xFFu) {
        const uint32_t field[2] = { field_va, 0 };
        text = guest_thiscall(SCRIPT_FIELD_TEXT_VA, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), 2, field);
    }
    guest_thiscall(SCRIPT_DROP_VA, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), 0, NULL);
    return text;
}

/* thiscall (field, path or 0); ret 8; eax = the text or 0 */
void widgets_glue_widget_table_text(void)
{
    const uint32_t entry = g_esp;
    const Widget *widget = GUEST(const Widget, g_ecx);
    const uint32_t field = guest_arg(0), path = guest_arg(1);
    g_eax = widget_table_text(widget, field, path);
    g_esp = entry;
    guest_return(8);
}

/* 0x000FBEA0: construct what every widget begins with, from the script's table at `index`. */
static void widget_construct(uint32_t widget_va, uint32_t name_va, uint32_t index, uint32_t owner)
{
    Widget *w = GUEST(Widget, widget_va);
    const uint32_t name = widget_va + (uint32_t)offsetof(Widget, name), room = NAME_ROOM, lock = 1;
    const uint32_t place = widget_va + (uint32_t)offsetof(Widget, place);
    const uint32_t children = widget_va + (uint32_t)offsetof(Widget, children);
    w->vtable = WIDGET_BASE_VTABLE;
    w->unknown_0x04 = 0;
    w->owner = owner;
    guest_call(TEXT_COPY_BOUNDED_VA, name, name_va, 1, &room);
    w->name_crc = guest_call(STRING_CRC_VA, name, 0, 0, NULL);
    w->place = (WidgetLink){ place, place };
    w->listed = 0;
    w->children = (ChildList){ .ends = { children, children }, .link_at = (uint32_t)offsetof(Widget, place) };
    w->unknown_0x58 = 0;
    guest_thiscall(SCRIPT_PUSH_COPY_VA, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), 1, &index);
    w->table = guest_thiscall(SCRIPT_KEEP_VA, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), 1, &lock);
    const uint32_t handler[2] = { index, HANDLER_WORD_VA };
    guest_thiscall(SCRIPT_PUSH_FIELD_VA, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), 2, handler);
    w->handler = guest_thiscall(SCRIPT_KEEP_VA, GUEST_U32(GUI_SCRIPT_GLOBAL_VA), 1, &lock);
}

/* thiscall (name, index, owner); ret 0xC; eax = this */
void widgets_glue_widget_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t name = guest_arg(0), index = guest_arg(1), owner = guest_arg(2);
    g_esp = entry - 12u;
    widget_construct(self, name, index, owner);
    g_eax = self;
    g_esp = entry;
    guest_return(12);
}

/* 0x000F8E50, 0x000FD8F0: call a widget's method by name with the arguments from slot `first` on. The
 * game's own methods come first; the script's are found in the widget's table and get the module's
 * "this" table, the widget's and the arguments. Two modules of widgets, each with a stack of the
 * widgets whose methods are running. */
typedef struct { uint32_t running_va, self_table_va; } WidgetModule;
static const WidgetModule k_gui_widgets  = { 0x00285D60u, 0x002583B4u };
static const WidgetModule k_menu_widgets = { 0x00285DD0u, 0x00258440u };
/* the arguments; the first two are used again for the place in the running stack and the depth */
typedef struct {
    union { uint32_t name, pushed; } a;
    union { uint32_t first, depth; } b;
    uint32_t unused;
} MethodSlots;
typedef struct { uint32_t count, widget[]; } RunningWidgets;
#define RUNNING_PUSH_VA  0x000F8DE0u         /* thiscall (place *, widget) */
#define RUNNING_ERASE_VA 0x00133F50u         /* thiscall (from, to) */
enum { WIDGET_METHOD_SLOT = 3 };             /* vtable +0x0C: (name's CRC, first) -> results, or below 0 */

static uint32_t virtual_call(uint32_t object, uint32_t slot, unsigned nargs, const uint32_t *args)
{
    return guest_thiscall(GUEST(const uint32_t, GUEST_U32(object))[slot], object, nargs, args);
}

static uint32_t gui_depth(void) { return guest_thiscall(SCRIPT_DEPTH_VA, gui_script(), 0, NULL); }

static void script_method_run(uint32_t widget_va, const WidgetModule *module, int32_t arguments, uint32_t first,
                              uint32_t pushed_va)
{
    const uint32_t push[2] = { pushed_va, widget_va };
    guest_thiscall(RUNNING_PUSH_VA, module->running_va, 2, push);
    guest_thiscall(SCRIPT_PUSH_REF_VA, gui_script(), 1, GUEST(const uint32_t, module->self_table_va));
    guest_thiscall(SCRIPT_PUSH_REF_VA, gui_script(), 1, &GUEST(const Widget, widget_va)->table);
    for (int32_t i = 0; i < arguments; i++) {
        const uint32_t index = first + (uint32_t)i;
        guest_thiscall(SCRIPT_PUSH_COPY_VA, gui_script(), 1, &index);
    }
    const uint32_t call[2] = { (uint32_t)arguments + 2u, (uint32_t)SCRIPT_ALL_RESULTS };
    guest_thiscall(SCRIPT_CALL_VA, gui_script(), 2, call);
    const uint32_t last = module->running_va + GUEST(const RunningWidgets, module->running_va)->count * 4u;
    const uint32_t erase[2] = { last, last + 4u };
    guest_thiscall(RUNNING_ERASE_VA, module->running_va, 2, erase);
}

static uint32_t widget_method_call(uint32_t widget_va, const WidgetModule *module, MethodSlots *arg, uint32_t arg_va)
{
    const uint32_t name = arg->a.name, first = arg->b.first;
    const uint32_t own[2] = { guest_call(STRING_CRC_VA, name, 0, 0, NULL), first };
    const uint32_t done = virtual_call(widget_va, WIDGET_METHOD_SLOT, 2, own);
    if ((int32_t)done >= 0)
        return done;
    const int32_t arguments = (int32_t)(gui_depth() + 1u - first);
    const uint32_t table = GUEST(const Widget, widget_va)->table;
    guest_thiscall(SCRIPT_PUSH_REF_VA, gui_script(), 1, &table);
    arg->b.depth = gui_depth();
    const uint32_t field[2] = { gui_depth(), name };
    guest_thiscall(SCRIPT_PUSH_FIELD_VA, gui_script(), 2, field);
    const uint32_t method = gui_depth();
    if (guest_thiscall(SCRIPT_IS_FUNCTION_VA, gui_script(), 1, &method) & 0xFFu)
        script_method_run(widget_va, module, arguments, first, arg_va + (uint32_t)offsetof(MethodSlots, a));
    else
        guest_thiscall(SCRIPT_DROP_VA, gui_script(), 0, NULL);
    const uint32_t depth = arg->b.depth, results = gui_depth() - depth;
    guest_thiscall(SCRIPT_REMOVE_VA, gui_script(), 1, &depth);     /* the widget's table, under them */
    return results;
}

/* both: thiscall (name, first, unused); ret 0xC; eax = the number of results */
void widgets_glue_gui_widget_method_call(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    g_eax = widget_method_call(g_ecx, &k_gui_widgets, GUEST(MethodSlots, entry + 4u), entry + 4u);
    g_esp = entry;
    guest_return(12);
}

void widgets_glue_menu_widget_method_call(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    g_eax = widget_method_call(g_ecx, &k_menu_widgets, GUEST(MethodSlots, entry + 4u), entry + 4u);
    g_esp = entry;
    guest_return(12);
}

/* -- a widget that shows models, a tree of nodes -- */

#define RESOURCES_VA          0x000DAAF0u    /* () -> the resource system */
#define SHARED_MAKER_VA       0x00250EF8u    /* -> what makes shared objects of resources */
#define SHARED_OBJECT_VA      0x000E3500u    /* thiscall on it (resource) -> object, one more user */
#define SHARED_RELEASE_VA     0x000E35F0u    /* thiscall on it (object) */
#define SHARED_USE_VA         0x000E37E0u    /* thiscall on it (object) */
enum { RESOURCE_FIND_SLOT = 4 };             /* vtable +0x10: (type, name's CRC) -> resource or 0 */
#define NODE_BY_PATH_VA       0x000FA240u    /* thiscall ("a.b.c") -> node */
#define CLIP_START_VA         0x000CC780u    /* thiscall (clip, name, channel, blend, position) */
#define NODE_UPDATE_VA        0x000E2630u    /* thiscall () */
#define ANIMATOR_BIND_VA      0x000CB260u    /* thiscall () */
#define VIEW_CHANGED_VA       0x0019FF60u    /* thiscall () */

typedef struct { uint8_t unknown_0x00[0x18]; uint32_t model, instance; } ModelNode;    /* +0x18, +0x1C */
_Static_assert(offsetof(ModelNode, instance) == 0x1C, "ModelNode layout");
typedef struct {
    Widget    base;
    uint8_t   unknown_0x05C[0xB0 - 0x5C];
    uint32_t  view;              /* +0x0B0 */
    uint8_t   unknown_0x0B4[0xC0 - 0xB4];
    ModelNode root;              /* +0x0C0  the first node */
    uint8_t   unknown_0x0E0[0x3A0 - 0xE0];
    uint32_t  moving;            /* +0x3A0  a list: the nodes in motion */
} ModelWidget;
_Static_assert(offsetof(ModelWidget, root) == 0xC0, "ModelWidget layout");
_Static_assert(offsetof(ModelWidget, moving) == 0x3A0, "ModelWidget layout");
typedef struct { uint32_t next, prev, item; } MovingLink;

/* 0x000FA2A0: the node the script names at `index`, or the widget's first when it gives no name. */
static uint32_t model_widget_node(uint32_t widget_va, uint32_t index)
{
    if (guest_thiscall(SCRIPT_IS_STRING_VA, gui_script(), 1, &index) & 0xFFu) {
        const uint32_t path = guest_thiscall(SCRIPT_STRING_VA, gui_script(), 1, &index);
        return guest_thiscall(NODE_BY_PATH_VA, widget_va, 1, &path);
    }
    return widget_va + (uint32_t)offsetof(ModelWidget, root);
}

/* thiscall (index); ret 4; eax = the node */
void widgets_glue_model_widget_node(void)
{
    const uint32_t entry = g_esp, index = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = model_widget_node(g_ecx, index);
    g_esp = entry;
    guest_return(4);
}

/* A node in motion (0x000FA4F0 has the whole). */
typedef struct { uint8_t unknown_0x00[0xC]; uint32_t node; uint8_t unknown_0x10[0x1C]; uint32_t animator; } MovingNodeOf;
_Static_assert(offsetof(MovingNodeOf, animator) == 0x2C, "MovingNodeOf layout");
typedef struct { uint8_t unknown_0x000[0x1C4]; uint32_t node; } AnimatorOf;            /* +0x1C4 */
_Static_assert(offsetof(AnimatorOf, node) == 0x1C4, "AnimatorOf layout");
#define MODEL_TYPES_VA 0x002350CCu           /* the four types of resource a model can be, as CRCs */
enum { MODEL_TYPES = 4, OBJECT_DELETE_SLOT = 0, MODEL_INSTANCE_SLOT = 8 };
#define CLIP_BLEND_BITS 0x3DCCCCCDu          /* 0.1f */

static uint32_t model_by_name(uint32_t name_crc)
{
    for (uint32_t i = 0; i < MODEL_TYPES; i++) {
        const uint32_t find[2] = { GUEST(const uint32_t, MODEL_TYPES_VA)[i], name_crc };
        const uint32_t resource = virtual_call(guest_call(RESOURCES_VA, 0, 0, 0, NULL), RESOURCE_FIND_SLOT, 2, find);
        if (!resource)
            continue;
        const uint32_t model = guest_thiscall(SHARED_OBJECT_VA, GUEST_U32(SHARED_MAKER_VA), 1, &resource);
        if (model)
            return model;
    }
    return 0;
}

static uint32_t moving_node_of(uint32_t widget_va, uint32_t node_va)
{
    const uint32_t ends = widget_va + (uint32_t)offsetof(ModelWidget, moving);
    for (uint32_t link = GUEST_U32(ends); link != ends; link = GUEST(const MovingLink, link)->next)
        if (GUEST(const MovingNodeOf, GUEST(const MovingLink, link)->item)->node == node_va)
            return GUEST(const MovingLink, link)->item;
    return 0;
}

/* 0x000FAD20: give the node the script names at `index` another model; false when no model has that
 * name. A clip that plays on the node is stopped, and its animator bound to the new model. */
static bool model_widget_model_set(uint32_t widget_va, uint32_t name_crc, uint32_t *index_slot)
{
    static const uint32_t k_no_clip[5] = { 0, 0, 0, CLIP_BLEND_BITS, 0 };
    const uint32_t node_va = model_widget_node(widget_va, *index_slot), deleting = 1;
    *index_slot = node_va;               /* the original keeps the node there */
    const uint32_t model = model_by_name(name_crc);
    if (!model)
        return false;
    const uint32_t moving_va = moving_node_of(widget_va, node_va);
    ModelNode *node = GUEST(ModelNode, node_va);
    if (moving_va && GUEST(const MovingNodeOf, moving_va)->animator)
        guest_thiscall(CLIP_START_VA, GUEST(const MovingNodeOf, moving_va)->animator, 5, k_no_clip);
    if (node->instance)
        virtual_call(node->instance, OBJECT_DELETE_SLOT, 1, &deleting);
    node->model = model;
    node->instance = virtual_call(model, MODEL_INSTANCE_SLOT, 0, NULL);
    guest_thiscall(NODE_UPDATE_VA, node_va, 0, NULL);
    if (moving_va && GUEST(const MovingNodeOf, moving_va)->animator) {
        const uint32_t animator = GUEST(const MovingNodeOf, moving_va)->animator;
        GUEST(AnimatorOf, animator)->node = node_va;
        guest_thiscall(ANIMATOR_BIND_VA, animator, 0, NULL);
    }
    guest_thiscall(VIEW_CHANGED_VA, GUEST(const ModelWidget, widget_va)->view, 0, NULL);
    return true;
}

/* thiscall (name's CRC, index); ret 8; al = whether there is such a model */
void widgets_glue_model_widget_model_set(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 20u;
    g_eax = model_widget_model_set(g_ecx, name, GUEST(uint32_t, entry + 8u));
    g_esp = entry;
    guest_return(8);
}

/* 0x000FD0B0: give a list its model, by name. It keeps the first it gets; true when it has this one. */
#define LIST_MODEL_TYPE 0x9709513Eu          /* type CRC; the word is not known */
typedef struct { uint8_t unknown_0x00[0xC0]; uint32_t model; } ListWidget;             /* +0xC0 */
_Static_assert(offsetof(ListWidget, model) == 0xC0, "ListWidget layout");

static bool list_widget_model_set(ListWidget *list, uint32_t name_va)
{
    const uint32_t resources = guest_call(RESOURCES_VA, 0, 0, 0, NULL);
    const uint32_t find[2] = { LIST_MODEL_TYPE, guest_call(STRING_CRC_VA, name_va, 0, 0, NULL) };
    const uint32_t model = virtual_call(resources, RESOURCE_FIND_SLOT, 2, find);
    if (!model || (list->model && list->model != model))
        return false;
    if (!list->model) {
        list->model = model;
        guest_thiscall(SHARED_USE_VA, GUEST_U32(SHARED_MAKER_VA), 1, &model);
    }
    return true;
}

/* thiscall (name); ret 4; al = whether it has that model */
void widgets_glue_list_widget_model_set(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 12u;
    g_eax = list_widget_model_set(GUEST(ListWidget, g_ecx), name);
    g_esp = entry;
    guest_return(4);
}

/* -- the ends of widgets -- */

uint32_t memory_finish_delete(uint32_t self, uint32_t flags);   /* free it if bit 0 says so; returns it */
#define SCRIPTED_VTABLE        0x002350A4u
#define SCRIPTED_DESTROY_VA    0x000F86E0u   /* thiscall (): of the class just above Widget */
#define WIDGET_DESTROY_VA      0x000FBF40u   /* thiscall () */

/* 0x000F8970: the deleting destructor of the class just above Widget. */
void widgets_glue_scripted_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    GUEST(Widget, self)->vtable = SCRIPTED_VTABLE;
    guest_thiscall(WIDGET_DESTROY_VA, self, 0, NULL);
    g_eax = memory_finish_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x00100090: destroy a picture: it gives back its material. */
#define PICTURE_VTABLE 0x0023529Cu
typedef struct { Widget base; uint8_t unknown_0x05C[0x128 - 0x5C]; uint32_t material; } PictureWidget;   /* +0x128 */
_Static_assert(offsetof(PictureWidget, material) == 0x128, "PictureWidget layout");

static void picture_destroy(uint32_t picture_va)
{
    PictureWidget *picture = GUEST(PictureWidget, picture_va);
    const uint32_t material = picture->material;
    picture->base.vtable = PICTURE_VTABLE;
    if (material)
        guest_thiscall(SHARED_RELEASE_VA, GUEST_U32(SHARED_MAKER_VA), 1, &material);
    guest_thiscall(SCRIPTED_DESTROY_VA, picture_va, 0, NULL);
}

/* thiscall; plain ret (a tail jump to the base's); no result */
void widgets_glue_picture_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    picture_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00100440: the same, and free it. thiscall (flags); ret 4; eax = this */
void widgets_glue_picture_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    picture_destroy(self);
    g_eax = memory_finish_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x00104100: destroy a widget that owns an object and shares a material, and free it. */
#define SHAPE_VTABLE 0x00235604u
typedef struct { Widget base; uint8_t unknown_0x5C[0xB0 - 0x5C]; uint32_t shape, material; } ShapeWidget;   /* +0xB0, +0xB4 */
_Static_assert(offsetof(ShapeWidget, material) == 0xB4, "ShapeWidget layout");

static void shape_destroy(uint32_t widget_va)
{
    ShapeWidget *w = GUEST(ShapeWidget, widget_va);
    const uint32_t material = w->material, deleting = 1;
    w->base.vtable = SHAPE_VTABLE;
    if (material)
        guest_thiscall(SHARED_RELEASE_VA, GUEST_U32(SHARED_MAKER_VA), 1, &material);
    if (w->shape)
        virtual_call(w->shape, OBJECT_DELETE_SLOT, 1, &deleting);
    guest_thiscall(SCRIPTED_DESTROY_VA, widget_va, 0, NULL);
}

/* thiscall (flags); ret 4; eax = this */
void widgets_glue_shape_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    shape_destroy(self);
    g_eax = memory_finish_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x000FDDA0: destroy a menu: the array of its entries, the list of its listeners, then the widget. */
#define MENU_VTABLE           0x00235160u
#define ARRAY_ERASE_VA        0x00011C50u    /* thiscall (from, to) */
#define LIST_ERASE_RANGE_VA   0x0006D510u    /* thiscall (place *, from, to) */
#define GAME_FREE_VA          0x0006B710u    /* cdecl (block) */
#define ALLOCATOR_VA          0x000D8110u    /* () -> the allocator */
enum { ALLOCATOR_FREE_SLOT = 2 };
typedef struct { uint32_t count, room, entries; } EntryArray;
typedef struct { WidgetLink ends; uint32_t unknown_0x08[4]; uint32_t nodes; uint8_t owns_nodes; } PooledList;   /* +0x18, +0x1C */
_Static_assert(offsetof(PooledList, owns_nodes) == 0x1C, "PooledList layout");
typedef struct {
    Widget     base;
    uint32_t   unknown_0x5C;
    PooledList listeners;        /* +0x60 */
    uint8_t    unknown_0x80[0x8C - 0x80];
    EntryArray entries;          /* +0x8C */
} MenuWidget;
_Static_assert(offsetof(MenuWidget, listeners) == 0x60, "MenuWidget layout");
_Static_assert(offsetof(MenuWidget, entries) == 0x8C, "MenuWidget layout");

static void menu_destroy(uint32_t menu_va, uint32_t place_va)
{
    MenuWidget *menu = GUEST(MenuWidget, menu_va);
    const uint32_t list = menu_va + (uint32_t)offsetof(MenuWidget, listeners);
    menu->base.vtable = MENU_VTABLE;
    const uint32_t all[2] = { menu->entries.entries, menu->entries.entries + menu->entries.count * 4u };
    guest_thiscall(ARRAY_ERASE_VA, menu_va + (uint32_t)offsetof(MenuWidget, entries), 2, all);
    guest_call(GAME_FREE_VA, 0, 0, 1, &menu->entries.entries);
    const uint32_t erase[3] = { place_va, menu->listeners.ends.next, list };
    guest_thiscall(LIST_ERASE_RANGE_VA, list, 3, erase);
    if (menu->listeners.owns_nodes) {
        const uint32_t nodes = menu->listeners.nodes;
        virtual_call(guest_call(ALLOCATOR_VA, 0, 0, 0, NULL), ALLOCATOR_FREE_SLOT, 1, &nodes);
    }
    guest_thiscall(WIDGET_DESTROY_VA, menu_va, 0, NULL);
}

/* thiscall; plain ret; no result; the place the erasing gives back is a local under the return address */
void widgets_glue_menu_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    menu_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* ------------------------------------- the modules: their start and their end */

#define SCRIPT_SET_NUMBER_VA    0x001395C0u  /* thiscall (name, int): a field of the table on top */
#define SCRIPT_SET_FUNCTION_VA  0x001395F0u  /* thiscall (name, function) */
#define CONTROLLER_CODE_VA      0x000FF270u  /* ecx = which generic input -> its code */
#define STICK_NAMES_VA          0x00104550u  /* thiscall (): adds the sticks' names, and more */
typedef struct { uint32_t name_va, value; } ScriptName;

/* 0x00100C70: tell the script about the controllers: the numbers of the generic inputs, the functions,
 * and the kinds of events. */
static void script_controllers_register(uint32_t script)
{
    static const uint32_t k_generic[] = {    /* GENERIC_ ... */
        0x00235474u /* P1 */, 0x00235468u /* P2 */, 0x0023545Cu /* P3 */, 0x00235450u /* P4 */,
        0x00235440u /* LEFT */, 0x00235430u /* RIGHT */, 0x00235424u /* UP */, 0x00235414u /* DOWN */,
        0x00235408u /* SL */, 0x002353FCu /* SR */, 0x002353F0u /* AL */, 0x002353E4u /* AR */,
        0x002353D4u /* START */,
    };
    static const ScriptName k_functions[] = {
        { 0x002353C4u, 0x001009B0u },        /* GetConnected */
        { 0x002353B8u, 0x00100A00u },        /* GetDigital */
        { 0x002353ACu, 0x00100A60u },        /* GetAnalog */
        { 0x002353A4u, 0x00100AC0u },        /* GetAxis */
        { 0x00235398u, 0x00100B20u },        /* SetMotor */
        { 0x0023538Cu, 0x00100B80u },        /* SetAccess */
        { 0x00235380u, 0x00100BD0u },        /* GetAccess */
        { 0x00235374u, 0x00100940u },        /* ClearAccess */
        { 0x00235360u, 0x00100C10u },        /* SetEventDisableTime */
        { 0x00235354u, 0x00100960u },        /* SetVibrate */
    };
    static const ScriptName k_numbers[] = {
        { 0x00235348u, CONTROLLERS },        /* MAX_PORTS */
        { 0x00235338u, 0 }, { 0x00235324u, 1 },                          /* DEVICE_CONNECT, _DISCONNECT */
        { 0x00235314u, 2 }, { 0x00235304u, 3 }, { 0x002352F4u, 4 },      /* BUTTON_PRESS, _REPEAT, _RELEASE */
        { 0x002352ECu, 5 }, { 0x002352E0u, 6 }, { 0x002352D4u, 7 }, { 0x002352C8u, 8 },   /* MOVE_UP, _DOWN, _LEFT, _RIGHT */
    };
    for (uint32_t i = 0; i < sizeof(k_generic) / sizeof(k_generic[0]); i++) {
        const uint32_t set[2] = { k_generic[i], guest_thiscall(CONTROLLER_CODE_VA, i, 0, NULL) };
        guest_thiscall(SCRIPT_SET_NUMBER_VA, script, 2, set);
    }
    for (uint32_t i = 0; i < sizeof(k_functions) / sizeof(k_functions[0]); i++)
        guest_thiscall(SCRIPT_SET_FUNCTION_VA, script, 2, &k_functions[i].name_va);
    for (uint32_t i = 0; i < sizeof(k_numbers) / sizeof(k_numbers[0]); i++)
        guest_thiscall(SCRIPT_SET_NUMBER_VA, script, 2, &k_numbers[i].name_va);
    guest_thiscall(STICK_NAMES_VA, script, 0, NULL);
}

/* ecx = the script's state; plain ret (a tail jump); no result */
void widgets_glue_script_controllers_register(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    script_controllers_register(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* What a module of widgets keeps: the widget it shows now, and a flag. */
typedef struct { uint32_t current; uint8_t flag; } ModuleState;
#define GUI_MODULE_PLACE_VA    0x00258470u   /* -> ModuleState */
#define FRONT_END_PART_AT_PATH_VA 0x000FBD90u
#define MENU_MODULE_PLACE_VA   0x00258548u
#define CURVES_REGISTER_VA     0x000FD050u   /* (): the curves of the tweens, by name */
#define SCREEN_LISTS_MAKE_VA   0x000F8D40u   /* (): the widgets' list by name; the size of a pixel */
#define DOES_NOTHING_HERE_VA   0x00029B30u
#define SCREEN_CALLBACK_VA     0x000FEA90u
#define CALLBACK_ADD_VA        0x000F9F90u   /* ecx = the function */
#define CALLBACK_REMOVE_VA     0x000F8C40u
#define GUI_REGISTER_VA        0x000FE970u   /* (): the module's functions for the script */
#define TYPEFACES_FORGET_VA    0x00101950u
#define SCREEN_LISTS_FREE_VA   0x000F9FF0u
#define CURVES_FREE_VA         0x000FD070u
#define MENU_LISTS_MAKE_VA     0x000FD750u
#define MENU_REGISTER_VA       0x000FFCA0u
enum { WIDGET_DELETE_SLOT = 2 };             /* vtable +0x08: (1) */

static void call_plain(uint32_t va, uint32_t ecx) { guest_thiscall(va, ecx, 0, NULL); }

extern __thread uint32_t g_fs_base;

/* The CRT's strtok state is reached through the thread's TLS slot (0x0013F049).
 * The normal slot is used when the TLS state flag is nonzero; otherwise the
 * runtime uses its static slot.  The state is allocated if its slot is zero,
 * so that path has no write range known before the call. */
#define GUI_CRT_TLS_INDEX_VA          0x00270948u
#define GUI_CRT_TLS_FALLBACK_SLOT_VA  0x00287D24u
#define GUI_CRT_TLS_BASE_OFF          0x04u
#define GUI_CRT_TLS_STATE_OFF         0x28u
#define GUI_CRT_TLS_ENTRY_OFF         0x0Cu
#define GUI_CRT_STRTOK_NEXT_OFF       0x18u

static uint32_t gui_part_at_path_part(uint32_t part)
{
    if (!part) {
        const ModuleState *module = GUEST(const ModuleState, GUEST_U32(GUI_MODULE_PLACE_VA));
        part = module->current;
    }
    return part;
}

/* Find a front-end part by path, using the module's current widget when no part is supplied. */
static uint32_t gui_part_at_path(uint32_t part, uint32_t path)
{
    part = gui_part_at_path_part(part);
    if (!part)
        return 0;
    return guest_thiscall(FRONT_END_PART_AT_PATH_VA, part, 1, &path);
}

void widgets_glue_gui_part_at_path(void)
{
    const uint32_t part = g_edx, path = g_ecx;
    g_eax = gui_part_at_path(part, path);
    guest_return(0);
}

int widgets_writes_gui_part_at_path(GuestRange *out, int max)
{
    if (!gui_part_at_path_part(g_edx))
        return 0;

    const uint32_t tls = GUEST_U32(g_fs_base + GUI_CRT_TLS_STATE_OFF);
    uint32_t slot = GUI_CRT_TLS_FALLBACK_SLOT_VA;
    if (GUEST_U32(tls + GUI_CRT_TLS_STATE_OFF)) {
        const uint32_t index = GUEST_U32(GUI_CRT_TLS_INDEX_VA);
        const uint32_t base = GUEST_U32(g_fs_base + GUI_CRT_TLS_BASE_OFF);
        slot = GUEST_U32(base + index * 4u) + GUI_CRT_TLS_ENTRY_OFF;
    }
    const uint32_t state = GUEST_U32(slot);
    if (!state)
        return -1; /* the CRT would allocate its state and heap metadata */
    return add_write_range(out, max, 0, state + GUI_CRT_STRTOK_NEXT_OFF, sizeof(uint32_t));
}

/* 0x000FEDC0: start the GUI's module. */
static void gui_module_start(void)
{
    const uint32_t module = GUEST_U32(GUI_MODULE_PLACE_VA);
    if (module) {
        GUEST(ModuleState, module)->current = 0;
        GUEST(ModuleState, module)->flag = 0;
    }
    call_plain(CURVES_REGISTER_VA, 0);
    call_plain(SCREEN_LISTS_MAKE_VA, 0);
    call_plain(DOES_NOTHING_HERE_VA, 0);
    call_plain(CALLBACK_ADD_VA, SCREEN_CALLBACK_VA);
    call_plain(GUI_REGISTER_VA, 0);
}

/* 0x000FEE00: end it: delete the widget it shows, and free what the start made. */
static void gui_module_end(void)
{
    const uint32_t current = GUEST(const ModuleState, GUEST_U32(GUI_MODULE_PLACE_VA))->current, deleting = 1;
    if (current) {
        virtual_call(current, WIDGET_DELETE_SLOT, 1, &deleting);
        GUEST(ModuleState, GUEST_U32(GUI_MODULE_PLACE_VA))->current = 0;
    }
    call_plain(CALLBACK_REMOVE_VA, SCREEN_CALLBACK_VA);
    call_plain(TYPEFACES_FORGET_VA, 0);
    call_plain(SCREEN_LISTS_FREE_VA, 0);
    call_plain(CURVES_FREE_VA, 0);
}

/* 0x000FFD70: start the menus' module. */
static void menu_module_start(void)
{
    const uint32_t module = GUEST_U32(MENU_MODULE_PLACE_VA);
    if (module) {
        GUEST(ModuleState, module)->current = 0;
        GUEST(ModuleState, module)->flag = 1;
    }
    call_plain(MENU_LISTS_MAKE_VA, 0);
    call_plain(MENU_REGISTER_VA, 0);
}

/* all three: no arguments; plain ret (the last call is a tail jump); no result */
void widgets_glue_gui_module_start(void)  { gui_module_start(); guest_return(0); }
void widgets_glue_gui_module_end(void)    { gui_module_end(); guest_return(0); }
void widgets_glue_menu_module_start(void) { menu_module_start(); guest_return(0); }

/* 0x00101970: the typeface made of the resource with this name, made at its first use; 0 when there is
 * no such resource. */
#define TYPEFACE_TYPE     0x78D5CFD4u        /* type CRC; the word is not known */
#define TYPEFACES_VA      0x002585ACu        /* a list; its count at +0x0C */
#define TYPEFACE_MAKE_VA  0x001A18F0u        /* fastcall (room, resource) -> typeface */
#define GAME_ALLOC_VA     0x0006B6F0u        /* cdecl (bytes) */
enum { TYPEFACE_ROOM = 0x400 };
typedef struct { uint32_t unknown_0x00, resource; } Typeface;    /* +0x04 */
typedef struct { uint32_t next, prev, typeface; } TypefaceLink;
typedef struct { uint32_t next, prev, unknown_0x08, count; } TypefaceList;

static uint32_t typeface_by_name(uint32_t name_crc)
{
    const uint32_t find[2] = { TYPEFACE_TYPE, name_crc };
    const uint32_t resource = virtual_call(guest_call(RESOURCES_VA, 0, 0, 0, NULL), RESOURCE_FIND_SLOT, 2, find);
    if (!resource)
        return 0;
    TypefaceList *list = GUEST(TypefaceList, TYPEFACES_VA);
    for (uint32_t link = list->next; link != TYPEFACES_VA; link = GUEST(const TypefaceLink, link)->next)
        if (GUEST(const Typeface, GUEST(const TypefaceLink, link)->typeface)->resource == resource)
            return GUEST(const TypefaceLink, link)->typeface;
    const uint32_t typeface = guest_call(TYPEFACE_MAKE_VA, TYPEFACE_ROOM, resource, 0, NULL);
    const uint32_t last = list->prev, bytes = sizeof(TypefaceLink);
    const uint32_t link = guest_call(GAME_ALLOC_VA, 0, 0, 1, &bytes);
    if (link)
        *GUEST(TypefaceLink, link) = (TypefaceLink){ TYPEFACES_VA, last, typeface };
    list->prev = link;
    GUEST(TypefaceLink, last)->next = link;
    list->count++;
    return typeface;
}

/* ecx = the name's CRC; plain ret; eax = the typeface or 0 */
void widgets_glue_typeface_by_name(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = typeface_by_name(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000FA4F0: step a node in motion: turn it to where it is wanted, or spin it; play its clip; run its
 * two colour tweens; then let it take its place and choose its level of detail. */
typedef struct {
    uint32_t next, prev, unknown_0x08;
    uint32_t node;               /* +0x0C */
    float    spin;               /* +0x10  radians a second, for ever */
    float    wanted;             /* +0x14  the angle to turn to */
    float    turn;               /* +0x18  how fast: the part of what is left, per second; 0: do not */
    float    angle;              /* +0x1C */
    float    axis[3];            /* +0x20 */
    uint32_t animator;           /* +0x2C */
    uint8_t  unknown_0x30[0x20];
    Tween    colour;             /* +0x50 */
    Tween    second_colour;      /* +0x60 */
} MovingNode;
_Static_assert(offsetof(MovingNode, animator) == 0x2C, "MovingNode layout");
_Static_assert(offsetof(MovingNode, colour) == 0x50, "MovingNode layout");
_Static_assert(offsetof(MovingNode, second_colour) == 0x60, "MovingNode layout");
typedef struct { ModelNode base; uint8_t unknown_0x20[0x20]; float turned[4]; } TurnedNode;    /* +0x40 */
_Static_assert(offsetof(TurnedNode, turned) == 0x40, "TurnedNode layout");
/* What a node shows: two colours of its own. */
typedef struct { uint8_t unknown_0x00[8]; float second_colour[3]; uint8_t unknown_0x14[0xC]; float colour[4]; } ShownInstance;
_Static_assert(offsetof(ShownInstance, colour) == 0x20, "ShownInstance layout");
enum { SHOWN_KIND_TEXT = 7 };
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t kind;               /* +0x10 */
    uint8_t  unknown_0x14[8];
    uint32_t bounds[15];         /* +0x1C */
    uint32_t detailed;           /* +0x58  what its bounds come from, or 0 */
} ShownModel;
_Static_assert(offsetof(ShownModel, detailed) == 0x58, "ShownModel layout");
#define TWO_PI_VA            0x0022897Cu
#define ONE_DEGREE_VA        0x00225C1Cu
#define HALF_TURN_VA         0x002350C4u     /* pi */
#define PER_MILLISECOND_VA   0x00226178u     /* 0.001 */
#define TWO_TO_32            4294967296.0
#define TWO_PI_BITS          0x40C90FDBu
#define SMALL_STEP_BITS      0x3A83126Fu     /* 0.001 */
#define FRAME_MILLISECONDS_VA 0x000D8330u    /* () -> how long the last frame took */
#define FLOAT_ABS_VA         0x000D41A0u     /* (float) -> ST0 */
#define FLOAT_REMAINDER_VA   0x000D41B0u     /* (float, float) -> ST0 */
#define TURN_ABOUT_AXIS_VA   0x000D55D0u     /* registers: out, axis; (angle) */
#define ANIMATOR_STEP_VA     0x000CCD90u     /* thiscall (seconds) -> al: something plays */
#define SKELETON_UPDATE_VA   0x000F2420u     /* thiscall () */
#define COLOUR_AT_VA         0x000FA330u     /* thiscall on the curve (out, time) */
#define NODE_SETTLE_VA       0x000E2C90u     /* thiscall (float) */
#define DETAIL_SET_VA        0x0019FE30u     /* thiscall (0) */
#define DETAIL_BOUNDS_VA     0x0019FDA0u     /* thiscall (bounds) */
typedef struct { uint8_t unknown_0x000[0x1C0]; uint32_t skeleton; } AnimatorSkeleton;   /* +0x1C0 */
_Static_assert(offsetof(AnimatorSkeleton, skeleton) == 0x1C0, "AnimatorSkeleton layout");

static uint32_t float_word(float f)
{
    uint32_t bits;
    memcpy(&bits, &f, 4);
    return bits;
}

static double frame_seconds(void)
{
    const uint32_t ms = guest_call(FRAME_MILLISECONDS_VA, 0, 0, 0, NULL);
    double whole = (int32_t)ms;                                  /* fild knows signed numbers only */
    if ((int32_t)ms < 0)
        whole = x87_add(whole, TWO_TO_32);
    return x87_mul(whole, *GUEST(const float, PER_MILLISECOND_VA));
}

/* What is left to turn, the short way round, times how much of it this frame does; false when it is
 * within a degree. */
static bool turn_wanted(const MovingNode *m, float *angle)
{
    const float circle = *GUEST(const float, TWO_PI_VA);
    float left = (float)x87_sub(x87_add(m->wanted, circle), x87_add(m->angle, circle));
    const uint32_t left_word = float_word(left);
    guest_call(FLOAT_ABS_VA, 0, 0, 1, &left_word);
    const float away = (float)guest_pop_st0();
    if (!(away > *GUEST(const float, ONE_DEGREE_VA)))
        return false;
    if (away > *GUEST(const float, HALF_TURN_VA))
        left = left > 0.0f ? left - circle : left + circle;
    const float part = (float)x87_mul(frame_seconds(), m->turn);
    const float now = part > 0.0f ? (part > 1.0f ? 1.0f : part) : 0.0f;
    *angle = (float)x87_add(x87_mul(now, left), m->angle);
    return true;
}

static bool moving_node_turn(uint32_t moving_va, uint32_t quat_va)
{
    MovingNode *m = GUEST(MovingNode, moving_va);
    float angle;
    if (m->turn != 0.0f) {
        if (!turn_wanted(m, &angle))
            return false;
    } else if (m->spin != 0.0f) {
        angle = (float)x87_add(x87_mul(frame_seconds(), m->spin), m->angle);
    } else {
        return false;
    }
    const uint32_t remainder[2] = { float_word(angle), TWO_PI_BITS };
    guest_call(FLOAT_REMAINDER_VA, 0, 0, 2, remainder);
    const double rest = guest_pop_st0();
    angle = (float)rest;
    if (rest < 0.0)
        angle += *GUEST(const float, TWO_PI_VA);
    m->angle = angle;
    const uint32_t angle_word = float_word(angle);
    guest_call(TURN_ABOUT_AXIS_VA, quat_va, moving_va + (uint32_t)offsetof(MovingNode, axis), 1, &angle_word);
    memcpy(GUEST(TurnedNode, m->node)->turned, GUEST(const float, quat_va), sizeof(float[4]));
    return true;
}

/* A tween's time moves on; at either end it turns round, or rests when it has done its number (0: for
 * ever). False when it rests already. */
static bool tween_advance(Tween *tween, float seconds)
{
    if (tween->rate == 0.0f)
        return false;
    const float time = tween->rate * seconds + tween->time;
    tween->time = time;
    if (time > 1.0f)
        tween->time = 1.0f;
    else if (time < 0.0f)
        tween->time = 0.0f;
    else
        return true;
    tween->rate = tween->repeat == 1 ? 0.0f : 0.0f - tween->rate;
    if (tween->repeat)
        tween->repeat--;
    return true;
}

/* The tween's colour now; a part above 1 leaves the old one as it is. */
static void tween_colour(const Tween *tween, uint32_t value_va, float *colour, int parts)
{
    const uint32_t at[2] = { value_va, float_word(tween->time) };
    guest_thiscall(COLOUR_AT_VA, tween->curve, 2, at);
    for (int i = 0; i < parts; i++)
        if (GUEST(const float, value_va)[i] <= 1.0f)
            colour[i] = GUEST(const float, value_va)[i];
}

static void moving_node_animate(MovingNode *m)
{
    if (!m->animator)
        return;
    const uint32_t seconds = float_word((float)frame_seconds());
    if (guest_thiscall(ANIMATOR_STEP_VA, m->animator, 1, &seconds) & 0xFFu)
        guest_thiscall(SKELETON_UPDATE_VA, GUEST(const AnimatorSkeleton, m->animator)->skeleton, 0, NULL);
}

static void moving_node_colour(MovingNode *m, uint32_t value_va)
{
    const uint32_t instance = GUEST(const ModelNode, m->node)->instance;
    if (!instance)
        return;
    ShownInstance *shown = GUEST(ShownInstance, instance);
    if (tween_advance(&m->colour, (float)frame_seconds()))
        tween_colour(&m->colour, value_va, shown->colour, 4);
    if (tween_advance(&m->second_colour, (float)frame_seconds()))
        tween_colour(&m->second_colour, value_va, shown->second_colour, 3);
}

static bool moving_node_step(uint32_t moving_va, uint32_t local_va)
{
    static const uint32_t k_small = SMALL_STEP_BITS, k_zero = 0;
    MovingNode *m = GUEST(MovingNode, moving_va);
    const bool turned = moving_node_turn(moving_va, local_va);
    moving_node_animate(m);
    moving_node_colour(m, local_va);
    guest_thiscall(NODE_SETTLE_VA, m->node, 1, &k_small);
    const uint32_t model_va = GUEST(const ModelNode, m->node)->model;
    const ShownModel *model = GUEST(const ShownModel, model_va);
    if (model_va && model->kind == SHOWN_KIND_TEXT && model->detailed) {
        const uint32_t bounds = model_va + (uint32_t)offsetof(ShownModel, bounds);
        guest_thiscall(DETAIL_SET_VA, model->detailed, 1, &k_zero);
        guest_thiscall(DETAIL_BOUNDS_VA, model->detailed, 1, &bounds);
    }
    return turned;
}

/* thiscall; plain ret; al = whether it turned. The quaternion, and later the colours, are a local under
 * the return address. */
void widgets_glue_moving_node_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x20u;
    g_eax = moving_node_step(g_ecx, entry - (uint32_t)sizeof(float[4]));
    g_esp = entry;
    guest_return(0);
}
