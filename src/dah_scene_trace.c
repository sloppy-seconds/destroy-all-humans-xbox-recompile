/*
 * Debug only: what the game's draw methods are given (docs/formats/assets.md,
 * "Scene graph"). Off unless DAH_SCENE_TRACE=<file> is set; then the three methods
 * below are routed through here. <flip> is the GPU thread's flip count, which runs
 * apart from the game thread: group lines by their render state, not by it.
 *
 *   M <flip> <this> <arg1> <arg2> <list> w <node words 0..0x5F> ret <return address>
 *     ctx <arg1 words 0..0x7F> own <owner words 0..0x7F> m <s:idx:material:type:id
 *     :stage0..3>...
 *       0x0E6E20, a mesh node's section draw (thiscall, 2 stack args). For each draw
 *       group it looks the group's material index up in a list: arg1+4, else
 *       [arg1]+0x40 (the owner, a meshdata object), else this+0x3C. Each stage is
 *       index/slot/texturedata name, from the texture table (0x27E73C, 20 bytes).
 *   L <flip> <this> <rs> t <node words 0..0x5F> rs <render state words 0..0x13F>
 *       0x0F6F70, a Lod node's draw. Render state +0x00: the node's world-view
 *       matrix, rows, translation in the fourth row.
 *   D <flip> <this> <rs> t ... rs ...      0x0EFF80, a mesh node's draw, the same.
 *   R <record> <words 0..0x8B>
 *       a material record as its factory (0x0E01B0, record in ecx) receives it,
 *       already relocated: compare with the disc bytes.
 *   O <flip> <object> <words 0..0xFF>
 *       a game object, the first time its per-frame visibility check (0x0AAE80)
 *       runs on it.
 *   C <flip> <animator> <clip> <arg2> <channel> <arg4> <arg5> s <stack words 0..0x7F>
 *     a <animator words 0x1C0..0x1DF>
 *       0x0CC780, a clip started on one of an animator's four channels (thiscall,
 *       5 stack args; the floats as hex). The stack words give the callers.
 *   A <flip> <this> <name> <channel> w <this words 0..0x7F>
 *       0x0FAF70, a clip started by name on an instance (thiscall, 6 stack args);
 *       the C line that follows, if any, is the start it makes.
 *   P <flip> <this> <name> <channel> w <this words 0..0x1F> o <[this] words 0..0xFF>
 *     r <return address>
 *       0x108EA0, a clip started by name through a controller (thiscall, 5 stack
 *       args): [this] is its owner (+0x18 a hierarchy), this+8 the animator. The r
 *       field is the caller's return address, which is how a clip name is traced back
 *       to the code that asked for it - no call site passes these names as a literal.
 *   T <flip> s <step> l <planned loop> r <loop at poll> p <buttons> t <lx ly rx ry>
 *       a route line starting, emitted by src/dah_route.c into this same stream. The
 *       point is ordering: a clip between T step N and T step N+1 belongs to window N,
 *       with no flip->loop offset inferred anywhere. The route's loop counter and the
 *       trace's flip counter drift ~1,600 loops apart over a long run, so any offset
 *       computed between them is invalid - see issues/039.
 *   Q <flip> r <return address> x <this> d <edx> a <args 0..11>
 *       0x057C10, the pair starter: takes two clip names and starts both channels, so
 *       its return address is the state handler that asked for the pair. Read with the
 *       N lines - a Q line is followed by the two N lines of the pair it requested.
 *       (Q, not M: M is already the visibility-node line.)
 *   N <flip> <this> r <return address> c <clip> n <secondary clip> a <args 3..12>
 *       0x07DDE0, the shared clip starter that reaches 0x108EA0 for everything the
 *       player plays (thiscall, 7 stack args: clip, secondary clip, channel, f1, f2,
 *       force, target; the a list runs on into the caller's frame). Captures made
 *       before `c` was added have no clip field: their `n` is the secondary clip,
 *       which is 0 for every on-foot locomotion call. Its return address
 *       is what tells the 16 callers of this routine apart - the P hook's r field only
 *       ever names this one routine.
 *   V <flip> <object> <flags +0x08> <mask> <+0x4C>
 *       0x0AAFF0, the per-frame visibility pass on an object (thiscall, through its
 *       vtable), the first time it runs on it; <mask> is the global [0x25B164]+0x4C
 *       its flags are tested against.
 *   Y <flip> <name crc> <n> Z <defined layer crcs ...>
 *       0x065630, the layer manager starting a layer (thiscall: &crc, n as a float's
 *       bits): what mission.StartLayer and <object>.StartLayer reach. Z lists the
 *       level's layer definitions ([this+0x50]: +4 count, +8 pointers, each +0 crc)
 *       and each one's address.
 */
#include <stdio.h>
#include <stdlib.h>

#include "readable/readable.h"

void sub_000E6E20(void);
void sub_000F6F70(void);
void sub_000EFF80(void);
void sub_000E01B0(void);
void sub_000AAE80(void);
void sub_000CC780(void);
void sub_000FAF70(void);
void sub_00108EA0(void);
void sub_000AAFF0(void);
void sub_00065630(void);
extern unsigned long dah_gpu_flips;

static int s_state;
static FILE *s_out;

int dah_scene_trace_armed(void)
{
    if (!s_state) {
        const char *p = getenv("DAH_SCENE_TRACE");
        s_state = 2;
        if (p && *p && (s_out = fopen(p, "w"))) {
            setvbuf(s_out, NULL, _IOFBF, 1 << 20);
            s_state = 1;
        }
    }
    return s_state == 1;
}

void dah_scene_trace_draw(void)
{
    uint32_t self = g_ecx, a1 = GUEST_U32(g_esp + 4), a2 = GUEST_U32(g_esp + 8);
    uint32_t list = 0, i;
    if (a1) {
        list = GUEST_U32(a1 + 4);
        if (!list && GUEST_U32(a1)) list = GUEST_U32(GUEST_U32(a1) + 0x40);
    }
    if (!list) list = GUEST_U32(self + 0x3C);
    fprintf(s_out, "M %lu %08X %08X %08X %08X w", dah_gpu_flips, self, a1, a2, list);
    for (i = 0; i < 0x60; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(self + i));
    fprintf(s_out, " ret %08X ctx", GUEST_U32(g_esp));
    for (i = 0; i < 0x80; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(a1 + i));
    fprintf(s_out, " own");
    for (i = 0; i < 0x80; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(GUEST_U32(a1) + i));
    fprintf(s_out, " m");
    {
        uint32_t secs = GUEST_U32(self + 0x4C);
        int n = (int)GUEST_U32(self + 0x50), s, k;
        for (s = 0; secs && list && s < n && s < 16; s++) {
            uint32_t items = GUEST_U32(secs + 32u * s + 0x1C);
            int ng = *GUEST(volatile int16_t, secs + 32u * s + 0x18);
            for (k = 0; items && k < ng && k < 64; k++) {
                int idx = *GUEST(volatile int16_t, items + 12u * k + 8);
                uint32_t m = GUEST_U32(list + 4u * idx);
                fprintf(s_out, " %d:%d:%08X:%08X:%08X", s, idx, m, m ? GUEST_U32(m) : 0, m ? GUEST_U32(m + 4) : 0);
                /* the four texture stages (record +0x6C): index, slot, texturedata name */
                for (int st = 0; m && st < 4; st++) {
                    /* a texture index once loaded (0x0E6840); its slot is in the texture
                     * table, 20-byte entries, slot pointer at 0x27E740 */
                    int32_t ti = (int32_t)GUEST_U32(m + 0x6C + 4u * st);
                    uint32_t sp = (ti >= 0 && ti < 0x400) ? GUEST_U32(0x27E740u + 20u * (uint32_t)ti) : 0;
                    fprintf(s_out, ":%d/%08X/%08X", ti, sp, sp ? GUEST_U32(sp + 24) : 0);
                }
            }
        }
    }
    fputc('\n', s_out);
    sub_000E6E20();
}

/* L <flip> <this> <rs> t <this words 0..0x5F> rs <render state words 0..0x13F>:
 * the Lod node's draw (0x0F6F70, thiscall, the render state on the stack), and the
 * same for the mesh node's draw (0x0EFF80) as D. */
static void dump_node(char tag, void (*orig)(void))
{
    uint32_t self = g_ecx, rs = GUEST_U32(g_esp + 4), i;
    fprintf(s_out, "%c %lu %08X %08X t", tag, dah_gpu_flips, self, rs);
    for (i = 0; i < 0x60; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(self + i));
    fprintf(s_out, " rs");
    for (i = 0; i < 0x140; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(rs + i));
    fputc('\n', s_out);
    orig();
}
void dah_scene_trace_lod(void)  { dump_node('L', sub_000F6F70); }
void dah_scene_trace_mesh(void) { dump_node('D', sub_000EFF80); }

/* R <record> <words 0..0x8B>: a material record as the loader's factory (0x0E01B0,
 * fastcall, the record in ecx) receives it, before 0x0E60A0 turns its texture stage
 * pointers into indices. */
void dah_scene_trace_matload(void)
{
    uint32_t r = g_ecx, i;
    fprintf(s_out, "R %08X", r);
    for (i = 0; i < 0x8C; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(r + i));
    fputc('\n', s_out);
    sub_000E01B0();
}

/* O <flip> <object> <words 0..0xFF>: each game object the first time its per-frame
 * visibility check (0x0AAE80, thiscall) runs on it. */
#define SEEN_SLOTS 4096
static uint32_t s_seen[SEEN_SLOTS];
void dah_scene_trace_object(void)
{
    uint32_t o = g_ecx, h = (o >> 4) & (SEEN_SLOTS - 1), i;
    while (s_seen[h] && s_seen[h] != o) h = (h + 1) & (SEEN_SLOTS - 1);
    if (!s_seen[h]) {
        s_seen[h] = o;
        fprintf(s_out, "O %lu %08X", dah_gpu_flips, o);
        for (i = 0; i < 0x100; i += 4)
            fprintf(s_out, " %08X", GUEST_U32(o + i));
        fputc('\n', s_out);
    }
    sub_000AAE80();
}

void dah_scene_trace_clip(void)
{
    uint32_t a = g_ecx, sp = g_esp, i;
    fprintf(s_out, "C %lu %08X %08X %08X %08X %08X %08X s", dah_gpu_flips, a,
            GUEST_U32(sp + 4), GUEST_U32(sp + 8), GUEST_U32(sp + 12),
            GUEST_U32(sp + 16), GUEST_U32(sp + 20));
    for (i = 0; i < 0x80; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(sp + i));
    fputs(" a", s_out);
    for (i = 0x1C0; i < 0x1E0; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(a + i));
    fputc('\n', s_out);
    sub_000CC780();
}

void dah_scene_trace_play(void)
{
    uint32_t t = g_ecx, sp = g_esp, i;
    fprintf(s_out, "A %lu %08X %08X %08X w", dah_gpu_flips, t, GUEST_U32(sp + 4),
            GUEST_U32(sp + 8));
    for (i = 0; i < 0x80; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(t + i));
    fputc('\n', s_out);
    sub_000FAF70();
}

/* The pair starter, one level above the N hook: sub_00057C10 takes two clip names and
 * starts both channels. Its return address is the state handler that asked for the pair,
 * which is the level the state -> pair mapping lives at. Read with the N lines: a Q line
 * is followed by the two N lines for the pair it asked for. */
void sub_00057C10(void);

void dah_scene_trace_route(int step, uint32_t start_loop, uint32_t rel,
                           uint16_t buttons, const int16_t sticks[4])
{
    if (!s_out)
        return;
    fprintf(s_out, "T %lu s %d l %u r %u p %04X t %d %d %d %d\n", dah_gpu_flips,
            step, start_loop, rel, buttons, sticks[0], sticks[1], sticks[2], sticks[3]);
}

void dah_scene_trace_pair(void)
{
    uint32_t sp = g_esp, i;
    fprintf(s_out, "Q %lu r %08X x %08X d %08X a", dah_gpu_flips, GUEST_U32(sp),
            g_ecx, g_edx);
    for (i = 4; i <= 0x30; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(sp + i));
    fputc('\n', s_out);
    sub_00057C10();
}

/* The shared clip starter, one level above the P hook: sub_0007DDE0 is the routine that
 * reaches 0x108EA0 for every clip the player plays, and its return address is what
 * separates the callers from each other. Its arguments are (clip, secondary clip,
 * channel, f1, f2, force, target): `c` is the clip, `n` the secondary animator's clip
 * (character+0x2EC), and `a` the rest from the channel on. `n` was once read as the
 * clip; for the locomotion caller (0x56DC0) it is 0, which hid the walk clips. */
void sub_0007DDE0(void);

void dah_scene_trace_anim(void)
{
    uint32_t sp = g_esp, i;
    fprintf(s_out, "N %lu %08X r %08X c %08X n %08X a", dah_gpu_flips, g_ecx,
            GUEST_U32(sp), GUEST_U32(sp + 4), GUEST_U32(sp + 8));
    for (i = 0xC; i <= 0x30; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(sp + i));
    fputc('\n', s_out);
    sub_0007DDE0();
}

void dah_scene_trace_ctl(void)
{
    uint32_t t = g_ecx, sp = g_esp, o = GUEST_U32(g_ecx), i;
    fprintf(s_out, "P %lu %08X %08X %08X w", dah_gpu_flips, t, GUEST_U32(sp + 4),
            GUEST_U32(sp + 12));
    for (i = 0; i < 0x20; i += 4)
        fprintf(s_out, " %08X", GUEST_U32(t + i));
    fputs(" o", s_out);
    for (i = 0; i < 0x100; i += 4)
        fprintf(s_out, " %08X", o ? GUEST_U32(o + i) : 0u);
    /* The caller, so a clip name can be traced back to the code that asked for it. The
     * lifted form pushes the return address before the call, so [esp] holds it. */
    fprintf(s_out, " r %08X", GUEST_U32(sp));
    fputc('\n', s_out);
    sub_00108EA0();
}

static uint32_t s_vseen[SEEN_SLOTS];
void dah_scene_trace_vis(void)
{
    uint32_t o = g_ecx, h = (o >> 4) & (SEEN_SLOTS - 1);
    while (s_vseen[h] && s_vseen[h] != o) h = (h + 1) & (SEEN_SLOTS - 1);
    if (!s_vseen[h]) {
        uint32_t g = GUEST_U32(0x0025B164u);
        s_vseen[h] = o;
        fprintf(s_out, "V %lu %08X %08X %08X %08X\n", dah_gpu_flips, o, GUEST_U32(o + 8),
                g ? GUEST_U32(g + 0x4C) : 0u, GUEST_U32(o + 0x4C));
    }
    sub_000AAFF0();
}

void dah_scene_trace_layer(void)
{
    uint32_t m = g_ecx, d = GUEST_U32(g_ecx + 0x50), n = 0, i;
    fprintf(s_out, "Y %lu %08X %08X Z", dah_gpu_flips, GUEST_U32(GUEST_U32(g_esp + 4)),
            GUEST_U32(g_esp + 8));
    if (d) n = GUEST_U32(d + 4);
    for (i = 0; i < n && i < 512; i++) {
        uint32_t e = GUEST_U32(d + 8 + 4 * i);
        fprintf(s_out, " %08X@%08X", e ? GUEST_U32(e) : 0u, e);
    }
    fputc('\n', s_out);
    (void)m;
    sub_00065630();
}
