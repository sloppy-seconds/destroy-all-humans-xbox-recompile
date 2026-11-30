/*
 * Framebuffer-window entry points for a build with no SDL2 window.
 *
 * On POSIX the toolkit's window is fb_present_sdl.c, and fb_present.c is
 * Windows-only, so those six symbols only exist there. This project runs its
 * window on SDL3 instead (src/dah_gpu_sdl3.c), and SDL2 and SDL3 cannot share
 * a process: they export the same names with different contracts, and one
 * process binds every caller to whichever library the linker sees first. The
 * loser fails quietly -- that is how audio sat broken for this whole project,
 * printing "audio init failed:" with an empty error because SDL3 had returned
 * true where SDL2 would have returned 0.
 *
 * So SDL2 is left out of the link entirely, and these are the entry points the
 * kernel bridge calls when a title changes display mode. They are deliberately
 * inert: the SDL3 back end presents at the flip, from the executor thread, and
 * picks the surface the executor last cleared. Taking these calls would mean
 * two owners of one window.
 */

#include <stdint.h>
#include <stdio.h>

/* AvSetDisplayMode tells the host which surface is now scanout, with its pitch
 * (and, separately, how many rows per displayed row when the title is running
 * 2x2 anti-aliased). The back end used to ignore this and guess from the
 * surfaces it saw cleared -- which held up across the shell and the intro and
 * then went black the moment the game flipped to a surface it had not cleared
 * first. The title says which surface to show; take the answer when it is
 * given rather than inferring it. */
static volatile uint32_t s_flip_va;
static volatile uint32_t s_flip_pitch;
static volatile uint32_t s_flip_aa = 1;

void dah_fb_flip_get(uint32_t *va, uint32_t *pitch, uint32_t *aa)
{
    __atomic_load(&s_flip_va, va, __ATOMIC_RELAXED);
    __atomic_load(&s_flip_pitch, pitch, __ATOMIC_RELAXED);
    __atomic_load(&s_flip_aa, aa, __ATOMIC_RELAXED);
}

void xbox_FramebufferWindowSet(uint32_t fb_va, uint32_t pitch)
{
    __atomic_store_n(&s_flip_va, fb_va, __ATOMIC_RELAXED);
    __atomic_store_n(&s_flip_pitch, pitch, __ATOMIC_RELAXED);
}

void xbox_FramebufferWindowSetAA(uint32_t sy)
{
    __atomic_store_n(&s_flip_aa, sy ? sy : 1, __ATOMIC_RELAXED);
}

void xbox_FramebufferWindowStart(void)
{
}

void xbox_FramebufferWindowPresent(uint32_t fb_va, uint32_t pitch)
{
    (void)fb_va;
    (void)pitch;
}

/* The title bar belongs to the SDL3 back end, which puts the frame rate there:
 * the fastest way to tell "rendering slowly" from "not rendering at all". */
void xbox_FramebufferWindowSetTitle(const uint16_t *name, int max_chars)
{
    (void)name;
    (void)max_chars;
}

void xbox_FramebufferWindowFrameStats(uint32_t draws)
{
    (void)draws;
}

/* With the SDL2/OpenGL COM back end (d3d8_gl.c) out of the build, the one
 * symbol the rest of the runtime still references has to come from somewhere.
 * nv2a_pgraph_d3d11.c is the D3D11/DXVK presenter, which is not the path this
 * build takes -- the SDL3 pushbuffer back end is -- so there is no COM device
 * to hand back and NULL is the honest answer rather than a placeholder. */
void *xbox_GetD3DDevice(void);
void *xbox_GetD3DDevice(void)
{
    return 0;
}

/* With no host window toolkit to own the process entry point, the guest main
 * is the process main. */
int xbox_HostWindowMain(int (*guest_main)(void))
{
    return guest_main();
}
