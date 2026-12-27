/*
 * The x87 hardware model the generated code uses, offered to readable code
 * as plain functions, so readable files never include the generated header
 * (and its register/memory macros). These model the Pentium III, not libm:
 * integer stores honour the guest's rounding-control bits, and fsin/fcos
 * reduce the argument with the x87's 66-bit pi.
 */
#include "../recomp/gen/recomp_types.h"
#include "readable.h"

/* fistp to 32 bits under `control`'s RC bits; out of range or NaN gives
 * INT32_MIN (the "integer indefinite" a masked invalid stores). */
int32_t x87_store_int32(double value, uint16_t control)
{
    return (int32_t)recomp_fist(value, control, 32);
}

/* fistp to 64 bits, the same way (INT64_MIN when it does not fit). */
int64_t x87_store_int64(double value, uint16_t control)
{
    return recomp_fist(value, control, 64);
}

/* fcos: an operand of magnitude 2^63 or more is left unchanged (C2 set). */
double x87_fcos(double value)
{
    return recomp_fp_trig_in_range(value) ? recomp_x87_cos(value) : value;
}

double x87_fsin(double value)
{
    return recomp_fp_trig_in_range(value) ? recomp_x87_sin(value) : value;
}

double x87_frndint(double value)
{
    return recomp_frndint(value, g_fp_control_word);
}

double x87_expm1(double value)
{
    return recomp_expm1(value);
}

double x87_fscale(double value, double scale)
{
    return recomp_fscale(value, scale);
}

double x87_fprem(double a, double b, int nearest)
{
    return recomp_fprem(a, b, nearest);
}

int x87_fprem_pending(void)
{
    return (g_fp_cc & 0x0400u) != 0;
}

uint16_t x87_fpu_condition_codes(void)
{
    return g_fp_cc;
}

/* SSE rsqrtss, the toolkit's model (the host instruction's approximation). */
float sse_rsqrtss(float x)
{
    return recomp_rsqrtss(x);
}

/* fcom/fcomp against b: sets the condition codes exactly as the generated
 * code does (C0 less, C3 equal, C3|C2|C0 unordered), so a later fnstsw in
 * any code reads the same; returns them. */
uint16_t x87_compare(double a, double b)
{
    g_fp_cmp = RECOMP_FCMP(a, b);
    g_fp_cc = RECOMP_FCMP_CC(g_fp_cmp);
    return g_fp_cc;
}

/* An x87 compare made while another value sits on the stack, so the status
 * word it leaves shows the deeper TOP (fld; fcom; fnstsw; fstp). Returns
 * the condition codes; *status = the status word. */
uint16_t x87_compare_pushed(double pushed, double a, double b, uint16_t *status)
{
    uint16_t cc;
    g_fp_top = (g_fp_top + 7) & 7;
    g_fp_stack[g_fp_top] = pushed;
    cc = x87_compare(a, b);
    *status = x87_status_word();
    g_fp_top = (g_fp_top + 1) & 7;
    return cc;
}

/* What fnstsw ax reads now: the stack top in bits 11-13 and the codes. */
uint16_t x87_status_word(void)
{
    return (uint16_t)(((g_fp_top & 7u) << 11) | g_fp_cc);
}
