/*
 * HUD::Progression: the native GUI class (vtable 0x22AD38) the front end's
 * save screens use. Scripts call its native names to start a storage step;
 * on PROCESS it polls the storage flow's status record and calls back into
 * the script. Mirrored in TypeScript by web/headless/src/systems/gui.ts
 * (HUD::Progression) and storage.ts.
 *
 * Every routine here calls script functions or starts storage work, which the
 * shadow harness would do twice: their writes functions decline (-1, the
 * original runs alone), and they are checked with DAH_READABLE=on against the
 * game's Lua trace.
 */
#include "readable.h"

#include <stdbool.h>

/* the object's own fields */
#define PROG_BUSY(o)   (*GUEST(uint8_t, (o) + 0x98u))   /* a poll is due at +0x9C */
#define PROG_NEXT(o)   GUEST_U32((o) + 0x9Cu)           /* engine ms */
#define PROG_LAST(o)   GUEST_U32((o) + 0xA0u)           /* the last record's message */

/* the status record (0x0898E0 returns it) */
typedef struct {
    int32_t  kind;               /* +0x00 3..6 Boot/Index/Save/Load done; 2 a question; else working */
    int32_t  result;             /* +0x04 1: proceed */
    uint32_t message;            /* +0x08 a string, or 0 */
    int32_t  number;             /* +0x0C */
    uint32_t text1;              /* +0x10 a string, or 0 */
    uint32_t text2;              /* +0x14 a string, or 0 */
    uint32_t delay;              /* +0x18 ms to the next poll */
} FlowRecord;
_Static_assert(sizeof(FlowRecord) == 0x1C, "FlowRecord layout");

#define EV_PROCESS 15
#define PROGRESSION_STEP_VA 0x00063320u

#define MS_CLOCK_VA      0x000D83E0u
#define FLOW_STATUS_VA   0x000898E0u
#define GUI_STATE_VA     0x000FBCB0u   /* the GUI's script state */
#define CALL_BY_NAME_VA  0x000FDA50u   /* thiscall (name, flag, nargs, nresults) */
#define BASE_DISPATCH_VA 0x000FDFD0u   /* thiscall (event) */
#define BASE_NAMES_VA    0x000FE340u   /* thiscall (crc, arg index) */
#define FORMAT_VA        0x000D5410u   /* cdecl (buf, size, fmt, ...) */
#define STRING_CRC_VA    0x000D54A0u   /* fastcall (string, 0) */
#define L_PUSH_STRING_VA 0x00139130u
#define L_PUSH_NIL_VA    0x001390F0u
#define L_PUSH_NUMBER_VA 0x00139100u
#define L_POP_VA         0x001392D0u
#define L_ARG_INT_VA     0x001394F0u
#define L_ARG_STRING_VA  0x00139520u
#define L_ARG_TEST_VA    0x00139490u
#define SLOT_VALID_VA    0x00089850u   /* fastcall (slot) */
#define SLOT_ARG_VA      0x00063550u   /* thiscall (arg index): the 0-based slot */
#define FLOW_BOOT_VA     0x00089740u
#define FLOW_INDEX_VA    0x00089890u
#define FLOW_LOAD_VA     0x000897E0u   /* fastcall (slot) */
#define FLOW_ANSWER_VA   0x00089800u   /* fastcall (answer 0 | 1) */
#define FLOW_SAVE_VA     0x00089750u   /* fastcall (slot, how) */

/* engine strings */
#define S_UPDATE_DISPLAY 0x0022ADB0u
#define S_FLOW_INPUT1    0x0022AD98u
#define S_FLOW_INPUT2    0x0022ADA4u
#define S_FLOW_COMPLETE  0x0022AD58u   /* "Flow%sComplete" */
#define S_FLOW_STEP      0x0022AD4Cu   /* "Flow%s%s" */
#define S_PROCEED        0x0022AD70u
#define S_ABORT          0x0022AD68u
static const uint32_t STEP_NAME[4] = { 0x0022AD90u, 0x0022AD88u, 0x0022AD80u, 0x0022AD78u };  /* Boot Index Save Load */

/* name CRCs */
#define N_INDEX      0xCD634517u
#define N_LOAD       0xCCB3995Fu
#define N_SET_ANSWER 0xCE8900E1u
#define N_BOOT       0xD639420Du
#define N_SAVE       0xF786A569u
#define SAVE_NEW     0x07984B08u
#define SAVE_291892A6 0x291892A6u
#define SAVE_E18C643E 0xE18C643Eu

static uint32_t ms_now(void) { return guest_call(MS_CLOCK_VA, g_ecx, g_edx, 0, NULL); }
static uint32_t gui_state(void) { return guest_call(GUI_STATE_VA, g_ecx, g_edx, 0, NULL); }
static void push_string_or_nil(uint32_t s)
{
    if (s) guest_call(L_PUSH_STRING_VA, gui_state(), g_edx, 1, &s);
    else   guest_call(L_PUSH_NIL_VA, gui_state(), g_edx, 0, NULL);
}
static void pop(uint32_t n) { guest_call(L_POP_VA, gui_state(), g_edx, 1, &n); }
static void call_by_name(uint32_t self, uint32_t name, uint32_t flag, uint32_t nargs, uint32_t nresults)
{
    uint32_t a[4] = { name, flag, nargs, nresults };
    guest_call(CALL_BY_NAME_VA, self, g_edx, 4, a);
}

/* 0x00063320: one poll. The record's values go to the script's UpdateDisplay
 * when its message changed; a finished step calls Flow<step>Complete(word)
 * and Flow<step><word>, word "Proceed" for result 1, else "Abort"; a
 * question calls FlowInput1 or FlowInput2; anything else polls again after
 * the record's delay. `buf` is the original's 0x80-byte local. */
static void progression_step(uint32_t self, uint32_t buf)
{
    const FlowRecord *r = GUEST(const FlowRecord, guest_call(FLOW_STATUS_VA, self, g_edx, 0, NULL));
    if (r->message != PROG_LAST(self)) {
        uint32_t n = (uint32_t)r->number;
        push_string_or_nil(r->message);
        guest_call(L_PUSH_NUMBER_VA, gui_state(), g_edx, 1, &n);
        push_string_or_nil(r->text1);
        push_string_or_nil(r->text2);
        call_by_name(self, S_UPDATE_DISPLAY, 1, 4, 0);
        pop(4);
    }
    PROG_LAST(self) = r->message;
    uint32_t delay = r->delay;
    PROG_BUSY(self) = 1;
    PROG_NEXT(self) = ms_now() + delay;

    if (r->kind == 2) {
        PROG_BUSY(self) = 0;
        call_by_name(self, r->text2 ? S_FLOW_INPUT2 : S_FLOW_INPUT1, 1, 0, 0);
        return;
    }
    if (r->kind < 3 || r->kind > 6)
        return;
    uint32_t step = STEP_NAME[r->kind - 3];
    PROG_BUSY(self) = 0;
    uint32_t word = r->result == 1 ? S_PROCEED : S_ABORT;
    guest_call(L_PUSH_STRING_VA, gui_state(), g_edx, 1, &word);
    uint32_t f1[4] = { buf, 0x80, S_FLOW_COMPLETE, step };
    guest_call(FORMAT_VA, 0, g_edx, 4, f1);
    call_by_name(self, buf, 0, 1, 0);
    pop(1);
    uint32_t f2[5] = { buf, 0x80, S_FLOW_STEP, step, word };
    guest_call(FORMAT_VA, 0, g_edx, 5, f2);
    call_by_name(self, buf, 0, 0, 0);
}

void progression_glue_step(void)
{
    uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 0x8Cu;               /* 0x80 of locals, ebp esi edi */
    progression_step(self, entry - 0x80u);
    g_esp = entry;
    guest_return(0);
}

/* 0x00063510: on PROCESS, poll when one is due; then the base class. */
void progression_glue_event(void)
{
    uint32_t entry = g_esp, self = g_ecx, ev = guest_arg(0);
    g_esp = entry - 8u;                  /* esi edi */
    if (GUEST_U32(ev + 4u) == EV_PROCESS && PROG_BUSY(self) && ms_now() >= PROG_NEXT(self)) {
        guest_call(PROGRESSION_STEP_VA, self, g_edx, 0, NULL);
    }
    uint32_t r = guest_call(BASE_DISPATCH_VA, self, g_edx, 1, &ev);
    g_esp = entry;
    g_eax = r;
    guest_return(4);
}

/* 0x00063580: the native names. Each starts a step and marks the object busy
 * (a poll due now); SetAnswer is ignored while busy, Load with a bad slot does
 * nothing. Other names go to the base class. */
static uint32_t progression_name(uint32_t self, uint32_t crc, uint32_t arg)
{
    switch (crc) {
    case N_INDEX:
        guest_call(FLOW_INDEX_VA, self, g_edx, 0, NULL);
        break;
    case N_LOAD: {
        uint32_t slot = guest_call(L_ARG_INT_VA, gui_state(), g_edx, 1, &arg) - 1u;
        if (!(guest_call(SLOT_VALID_VA, slot, g_edx, 0, NULL) & 0xFFu))
            return 0;
        guest_call(FLOW_LOAD_VA, slot, g_edx, 0, NULL);
        break;
    }
    case N_SET_ANSWER: {
        if (PROG_BUSY(self))
            return 0;
        int32_t n = (int32_t)guest_call(L_ARG_INT_VA, gui_state(), g_edx, 1, &arg);
        if (n == 1 || n == 2)
            guest_call(FLOW_ANSWER_VA, (uint32_t)(n - 1), g_edx, 0, NULL);
        break;
    }
    case N_BOOT:
        guest_call(FLOW_BOOT_VA, self, g_edx, 0, NULL);
        break;
    case N_SAVE: {
        uint32_t next = arg + 1u;
        uint32_t how = guest_call(L_ARG_STRING_VA, gui_state(), g_edx, 1, &next);
        uint32_t kind = guest_call(STRING_CRC_VA, how, 0, 0, NULL);
        if (kind == SAVE_NEW || kind == SAVE_E18C643E) {
            uint32_t slot = guest_call(SLOT_ARG_VA, self, g_edx, 1, &arg);
            guest_call(FLOW_SAVE_VA, slot, kind == SAVE_NEW ? 1u : 2u, 0, NULL);
        } else if (kind == SAVE_291892A6) {
            if (!(guest_call(L_ARG_TEST_VA, gui_state(), g_edx, 1, &arg) & 0xFFu))
                break;
            guest_call(FLOW_SAVE_VA, 0xFFFFFFFFu, 3, 0, NULL);
        }
        break;
    }
    default: {
        uint32_t a[2] = { crc, arg };
        return guest_call(BASE_NAMES_VA, self, g_edx, 2, a);
    }
    }
    PROG_BUSY(self) = 1;
    PROG_NEXT(self) = ms_now();
    return 0;
}

void progression_glue_name(void)
{
    uint32_t entry = g_esp, self = g_ecx, crc = guest_arg(0), arg = guest_arg(1);
    g_esp = entry - 8u;                  /* esi edi */
    uint32_t r = progression_name(self, crc, arg);
    g_esp = entry;
    g_eax = r;
    guest_return(8);
}

int progression_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }
