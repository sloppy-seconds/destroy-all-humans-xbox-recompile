/*
 * Empty two-argument hooks: routines the title calls with (a flag, a pointer)
 * that do nothing at all.
 *
 * 0x0009F2F0 takes two stack arguments and does nothing with them, so the call
 * has no effect. Nothing is written, so the readable function declares no range.
 */
#include "readable.h"

static void ignore_two_args(uint32_t flag, uint32_t target_va)
{
    (void)flag;
    (void)target_va;
}

void hooks_glue_ignore_two_args(void)
{
    ignore_two_args(guest_arg(0), guest_arg(1));
    /* residue: g_eax is not set, so the caller's eax passes through unchanged
     * (kept). It is registered as RET_INT so the harness's negative control has
     * a channel to corrupt; a void routine with no writes is untestable. */
    guest_return(8);
}

int hooks_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }
