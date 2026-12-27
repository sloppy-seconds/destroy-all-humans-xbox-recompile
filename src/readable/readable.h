/*
 * Readable C for routines of the title, beside the lifted code.
 *
 * Each routine here is written as ordinary C over typed structs, and reached
 * through a *glue* function that translates the guest calling convention (guest
 * registers and the guest stack) into a plain C call and back. The lifted
 * version in src/recomp/gen/ stays the reference: src/readable/registry.c can
 * run both on the same inputs and compare them (DAH_READABLE=shadow), and only
 * then switch to the readable one (DAH_READABLE=on). See docs/readable-c-plan.md.
 *
 * Naming: functions carry the retail VA and a descriptive name of our own.
 */
#ifndef DAH_READABLE_H
#define DAH_READABLE_H

#include <stddef.h>
#include <stdint.h>
#include <math.h>

/* ---- the guest state the lifted code works on (src/recomp/gen/recomp_types.h) */
extern __thread uint32_t g_eax, g_ecx, g_edx, g_esp;
extern __thread uint32_t g_ebx, g_esi, g_edi, g_ebp, g_seh_ebp;
extern __thread uint32_t g_eflags;
extern __thread double g_fp_stack[8];
extern __thread int g_fp_top;
extern __thread uint16_t g_fp_cc;
extern __thread uint16_t g_fp_control_word;
extern ptrdiff_t g_xbox_mem_offset;

/* A guest (32-bit Xbox) address as a host pointer. Guest structs therefore
 * hold guest addresses as uint32_t, never as host pointers. */
#define GUEST(type, va) \
    ((type *)(uintptr_t)((uintptr_t)(uint32_t)(va) + (uintptr_t)g_xbox_mem_offset))
#define GUEST_U32(va) (*GUEST(volatile uint32_t, (va)))

/* ---- glue helpers: what a guest call looks like on entry ----
 * On entry [esp] is the return address and the stack arguments follow it. */
static inline uint32_t guest_arg(unsigned i)       /* i-th stack argument */
{
    return GUEST_U32(g_esp + 4u + 4u * i);
}

/* Return to the caller, popping the return address and `arg_bytes` of stack
 * arguments (callee-pops conventions: stdcall, thiscall, fastcall). */
static inline void guest_return(unsigned arg_bytes)
{
    g_esp += 4u + arg_bytes;
}

/* The x87's precision control. The title runs with it set to single precision
 * (D3D sets it), so every arithmetic result is rounded to a 24-bit mantissa;
 * with double or extended precision selected the lifted code keeps a double.
 *
 * Precision control narrows the mantissa only, not the exponent: a result
 * below float's normal range (or above it) keeps 24 significant bits where a
 * cast to float would make it a subnormal (or inf). Same model as the
 * toolkit's recomp_fp_round24. The plain cast was wrong for tiny values --
 * found by spring_step (0x0005BEB0), whose velocity decays toward zero: 3
 * mismatches in 46,382 calls. */
static inline double x87_round24(double x)
{
    double ax = fabs(x);
    int e;
    if ((ax <= 3.4028234663852886e38 && ax >= 1.1754943508222875e-38) || ax == 0.0
        || x != x || ax == INFINITY)
        return (double)(float)x;
    x = frexp(x, &e);                    /* |x| in [0.5, 1): float-exact range */
    return ldexp((double)(float)x, e);
}

static inline double x87_round(double v)
{
    return (g_fp_control_word & 0x300u) ? v : x87_round24(v);
}

/* One x87 operation under the control word in force: the exact result,
 * rounded as the FPU would (x87_round). The arguments are doubles so a
 * float operand is not rounded to float first; for + - * / that gives the
 * same answer as the x87 in single precision, and the right one in double. */
static inline double x87_add(double a, double b) { return x87_round(a + b); }
static inline double x87_sub(double a, double b) { return x87_round(a - b); }
static inline double x87_mul(double a, double b) { return x87_round(a * b); }
static inline double x87_div(double a, double b) { return x87_round(a / b); }

double x87_frndint(double value);
double x87_expm1(double value);
double x87_fscale(double value, double scale);
double x87_fprem(double a, double b, int nearest);
int x87_fprem_pending(void);
uint16_t x87_fpu_condition_codes(void);

/* Return a floating-point value the x87 way: pushed onto the FPU stack (ST0). */
static inline void guest_return_st0(double v)
{
    g_fp_top = (g_fp_top + 7) & 7;
    g_fp_stack[g_fp_top] = v;
}

/* ---- calling other guest routines from a readable one ----
 * guest_call() makes a call the way the title's code does: arguments pushed
 * right to left, a return address, ecx/edx as given, then the routine through
 * the normal dispatch (manual overrides and readable versions first, then the
 * generated code). esp is put back afterwards, so it serves callee-pops and
 * caller-pops conventions alike. Returns eax; a float result is on the x87
 * stack (pop it with guest_pop_st0()).
 *
 * In shadow mode the routine runs twice (readable, then generated), so a callee
 * runs twice too: its writes must fall inside the caller's declared ranges (the
 * harness restores them between the runs), or the callee must be free of side
 * effects. */
extern void (*recomp_lookup(uint32_t))(void);
extern void (*recomp_lookup_manual(uint32_t))(void);

#define GUEST_CALL_RETURN_MARK 0xCA11BAC0u   /* stands in for the return address */

/* DAH_READABLE=trace (registry.c): while a readable routine is being checked
 * against a recording of the lifted one, its calls are answered from the recording
 * instead of executed. Zero otherwise: one thread-local load per call. */
extern __thread int g_readable_replay;
uint32_t readable_replay_call(uint32_t va, uint32_t ecx, unsigned nargs, const uint32_t *args);
/* DAH_READABLE_LEAFLOG (registry.c): while a cluster of readable routines runs, its
 * calls out of the cluster are recorded (with their effect) for a composed replay. */
extern __thread int g_readable_leaflog;
uint32_t readable_leaflog_call(uint32_t va, uint32_t ecx, uint32_t edx, unsigned nargs,
                               const uint32_t *args);

/* the call itself, with no hooks */
static inline uint32_t guest_call_raw(uint32_t va, uint32_t ecx, uint32_t edx,
                                      unsigned nargs, const uint32_t *args)
{
    uint32_t esp0 = g_esp;
    void (*fn)(void);
    for (unsigned i = nargs; i-- > 0;) {
        g_esp -= 4;
        GUEST_U32(g_esp) = args[i];
    }
    g_esp -= 4;
    GUEST_U32(g_esp) = GUEST_CALL_RETURN_MARK;
    g_ecx = ecx;
    g_edx = edx;
    fn = recomp_lookup_manual(va);
    if (!fn)
        fn = recomp_lookup(va);
    fn();
    g_esp = esp0;
    return g_eax;
}

/* A true tail jump (`jmp va` with the caller's stack as it stands): the callee sees the
 * original's own return address and argument slots, so stores it makes into those slots
 * (scratch) land where the original's do, and its `ret N` pops for the glue, which
 * therefore does not call guest_return. Use it only when guest_thiscall + guest_return
 * would differ, i.e. the callee writes its argument slots. Not seen by
 * DAH_READABLE=trace or the leaf log: a routine using it is checked by shadow and
 * replay only. */
static inline void guest_tail_jump(uint32_t va, uint32_t ecx)
{
    void (*fn)(void) = recomp_lookup_manual(va);
    if (!fn)
        fn = recomp_lookup(va);
    g_ecx = ecx;
    fn();
}

static inline uint32_t guest_call(uint32_t va, uint32_t ecx, uint32_t edx,
                                  unsigned nargs, const uint32_t *args)
{
    if (g_readable_replay)
        return readable_replay_call(va, ecx, nargs, args);
    if (g_readable_leaflog)
        return readable_leaflog_call(va, ecx, edx, nargs, args);
    return guest_call_raw(va, ecx, edx, nargs, args);
}

/* A call to one of the routines that also take an argument in edi, which the title's compiler gives
 * some functions used in one file only. edi is put back afterwards. */
static inline uint32_t guest_call_edi(uint32_t va, uint32_t ecx, uint32_t edi, unsigned nargs, const uint32_t *args)
{
    const uint32_t saved = g_edi;
    g_edi = edi;
    const uint32_t result = guest_call(va, ecx, 0, nargs, args);
    g_edi = saved;
    return result;
}

/* A thiscall: ecx = the object and edx left exactly as the caller left it. The
 * title's code does not set edx for a thiscall, so whatever it happens to hold is
 * an input to the callee; this says so once instead of every readable file
 * reaching for the register global. */
static inline uint32_t guest_thiscall(uint32_t va, uint32_t ecx, unsigned nargs,
                                      const uint32_t *args)
{
    return guest_call(va, ecx, g_edx, nargs, args);
}

/* A local array whose size is only known while the routine runs (`_alloca`): the title's
 * stack probe (0x00139D50, bytes in eax) touches the pages and moves esp down. It is called
 * for real, so DAH_READABLE=trace sees the call the original made, and as guest_call puts esp
 * back, esp is moved here. Returns the array's guest address; the glue restores esp. */
#define GUEST_STACK_PROBE_VA 0x00139D50u
static inline uint32_t guest_stack_alloc(uint32_t bytes)
{
    g_eax = bytes;
    guest_thiscall(GUEST_STACK_PROBE_VA, 0, 0, NULL);
    g_esp -= bytes;
    return g_esp;
}

/* A float moved through the x87 (fld then fstp): bit-exact, except that a
 * signalling NaN comes out quiet. The volatile keeps the compiler from
 * folding the round trip away. */
static inline float x87_float_copy(float f)
{
    volatile double d = f;
    return (float)d;
}

static inline double guest_pop_st0(void)
{
    double v = g_fp_stack[g_fp_top];
    g_fp_top = (g_fp_top + 1) & 7;
    return v;
}

/* Push a value onto the x87 stack: an argument for a routine that takes it in
 * ST0 (the C runtime's intrinsics do). */
static inline void guest_push_st0(double v)
{
    g_fp_top = (g_fp_top + 7) & 7;
    g_fp_stack[g_fp_top] = v;
}

/* Call a routine whose arguments are on the x87 stack (push them with
 * guest_push_st0) and whose result is ST0; ecx and edx pass through as the
 * caller left them. Returns that result, popped. */
static inline double guest_call_float(uint32_t va)
{
    guest_call(va, g_ecx, g_edx, 0, NULL);
    return guest_pop_st0();
}

/* The x87 control word in force: precision and rounding mode. */
static inline uint16_t x87_control_word(void) { return g_fp_control_word; }

/* ---- the x87 hardware model (x87.c) ---- */
int32_t x87_store_int32(double value, uint16_t control);
int64_t x87_store_int64(double value, uint16_t control);
double x87_fcos(double value);
float sse_rsqrtss(float x);          /* the toolkit's rsqrtss model */
uint16_t x87_compare(double a, double b);   /* fcom: sets the condition codes */
uint16_t x87_status_word(void);              /* what fnstsw ax reads */
uint16_t x87_compare_pushed(double pushed, double a, double b, uint16_t *status);
#define X87_C0 0x0100u
#define X87_C2 0x0400u
#define X87_C3 0x4000u
double x87_fsin(double value);
#define X87_RC_MASK     0x0C00u       /* rounding-control bits of the control word */
#define X87_RC_NEAREST  0x0000u
#define X87_RC_CHOP     0x0C00u

/* ---- registry (registry.c) ---- */
typedef void (*guest_fn)(void);

/* A guest memory range a routine may write, for the shadow comparison. */
/* ---- helpers shared between readable source files ----
 * Implemented in whichever subsystem file owns them; declared here so a second
 * user does not re-implement verified code. */
uint32_t highest_bit(uint32_t v);   /* small.c, 0x000DA190 */

typedef struct { uint32_t va, len; } GuestRange;

/* The most ranges a writes() function may declare for one call, and the most bytes
 * they may cover together (shadow snapshots them into one pool: many small ranges, a
 * word in each of 300 list members, fit as well as 64 whole 512-byte blocks). A call
 * declaring more ranges returns -1, more bytes is refused by the harness: either way
 * it is not compared (counted as skipped). */
#define READABLE_MAX_RANGES 512
#define READABLE_SNAP_BYTES (192u * 512u)   /* 96 KB: a pool free-list build
                                              * (0x00075470's callee) covers
                                              * 60 KB in one range */

/* The bytes a set of ranges covers (what READABLE_SNAP_BYTES bounds). */
static inline uint32_t guest_ranges_bytes(const GuestRange *r, int n)
{
    uint32_t total = 0;
    for (int k = 0; k < n; k++)
        total += r[k].len;
    return total;
}

/* The title's shared float constants in .rdata (tools/read_va.py shows them):
 * read them from the image, as the original does, rather than writing the literal. */
#define GAME_FLOAT_0_VA        0x00225C20u   /* 0.0f */
#define GAME_FLOAT_1_VA        0x00225C28u   /* 1.0f */
#define GAME_FLOAT_HALF_VA     0x00225C3Cu   /* 0.5f */
#define GAME_FLOAT_MINUS_1_VA  0x002262E8u   /* -1.0f */

/* Declare [va, va + len) in ranges of at most 512 bytes, from out[n] on.
 * Returns the new count, or -1 when that would take more than `max`
 * ranges (or n is already -1), so calls chain. */
static inline int add_write_range(GuestRange *out, int max, int n, uint32_t va, uint32_t len)
{
    while (len) {
        uint32_t part = len > 512 ? 512 : len;
        if (n < 0 || n >= max)
            return -1;
        out[n].va = va;
        out[n].len = part;
        n++;
        va += part;
        len -= part;
    }
    return n;
}

/* RET_AL: a bool in al ("mov al, 1" / "xor al, al"); the rest of eax is
 * whatever the callees left there, so only the low byte is compared. */
typedef enum { RET_INT, RET_ST0, RET_VOID, RET_AL } ReturnKind;

typedef struct {
    uint32_t va;                /* retail address */
    const char *name;           /* our descriptive name */
    guest_fn lifted;            /* the reference: src/recomp/gen */
    guest_fn glue;              /* readable version behind the guest ABI */
    ReturnKind ret;
    /* Fill up to `max` ranges the routine may write, from the entry state
     * (registers and stack as the caller left them). Returns the count. */
    int (*writes)(GuestRange *out, int max);   /* -1: too large to compare, run the original only */
} ReadableRoutine;

guest_fn dah_readable_lookup(uint32_t va);

#endif
