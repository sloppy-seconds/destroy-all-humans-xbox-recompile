/*
 * Vanity intro: plays the embedded MPEG-1 video (assets/, converted at build
 * time) before the game starts. Any key, mouse or controller button skips it;
 * closing its window quits the game.
 *
 * It runs in a forked child that exits when the video ends. The game process
 * must not touch the GPU driver before the guest memory layout is in place:
 * the NVIDIA driver then takes address space the fixed window at 0x80000000
 * needs, and the game dies at start-up (see main()). A child keeps every
 * driver mapping out of the game's address space.
 *
 * DAH_INTRO=0 skips it (the capture and benchmark scripts do, so their key
 * timings stay put). Also skipped headless and with no display.
 *
 * Decoder: pl_mpeg (third_party/pl_mpeg, MIT).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "dah_intro.h"

#ifdef DAH_INTRO_MPG

#include <SDL3/SDL.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#define PL_MPEG_IMPLEMENTATION
#include "pl_mpeg.h"
#pragma GCC diagnostic pop

static const unsigned char intro_mpg[] = {
#embed DAH_INTRO_MPG
};

typedef struct {
    SDL_Texture *tex;
    SDL_AudioStream *audio;
    int have_frame;
} Intro;

static void on_video(plm_t *plm, plm_frame_t *f, void *user)
{
    Intro *in = (Intro *)user;
    (void)plm;
    /* IYUV is Y, then U (Cb), then V (Cr): pl_mpeg's planes as they are. */
    SDL_UpdateYUVTexture(in->tex, NULL,
                         f->y.data, (int)f->y.width,
                         f->cb.data, (int)f->cb.width,
                         f->cr.data, (int)f->cr.width);
    in->have_frame = 1;
}

static void on_audio(plm_t *plm, plm_samples_t *s, void *user)
{
    Intro *in = (Intro *)user;
    (void)plm;
    if (in->audio)
        SDL_PutAudioStreamData(in->audio, s->interleaved,
                               (int)(s->count * 2 * sizeof(float)));
}

/* 0: ended or skipped, 2: window closed (quit the game). */
static int intro_play(void)
{
    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    Intro in = { 0 };
    plm_t *plm;
    int w, h, rc = 0, done = 0;
    Uint64 last;

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD))
        return 0;
    plm = plm_create_with_memory((uint8_t *)intro_mpg, sizeof intro_mpg, 0);
    if (!plm || !plm_probe(plm, 5000 * 1024)) {
        fprintf(stderr, "[INTRO] video unreadable, skipping\n");
        goto out;
    }
    w = plm_get_width(plm);
    h = plm_get_height(plm);
    if (!SDL_CreateWindowAndRenderer("Destroy All Humans!", w, h,
                                     SDL_WINDOW_RESIZABLE, &win, &ren))
        goto out;
    SDL_SetRenderLogicalPresentation(ren, w, h, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderVSync(ren, 1);
    in.tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_IYUV,
                               SDL_TEXTUREACCESS_STREAMING, w, h);
    if (!in.tex)
        goto out;

    if (plm_get_num_audio_streams(plm) > 0) {
        SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, plm_get_samplerate(plm) };
        in.audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                             &spec, NULL, NULL);
        if (in.audio) {
            SDL_ResumeAudioStreamDevice(in.audio);
            plm_set_audio_lead_time(plm, 0.1);
        }
    }
    plm_set_audio_enabled(plm, in.audio != NULL);
    plm_set_loop(plm, 0);
    plm_set_video_decode_callback(plm, on_video, &in);
    plm_set_audio_decode_callback(plm, on_audio, &in);

    last = SDL_GetTicksNS();
    while (!done) {
        SDL_Event ev;
        Uint64 now;
        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                done = 1; rc = 2; break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                done = 1; break;
            case SDL_EVENT_GAMEPAD_ADDED:
                SDL_OpenGamepad(ev.gdevice.which);
                break;
            default:
                break;
            }
        }
        now = SDL_GetTicksNS();
        plm_decode(plm, (double)(now - last) / 1e9);
        last = now;
        if (plm_has_ended(plm)) {
            /* Let the last of the audio play out (bounded). */
            Uint64 t0 = SDL_GetTicksNS();
            while (in.audio && SDL_GetAudioStreamQueued(in.audio) > 0 &&
                   SDL_GetTicksNS() - t0 < 500000000ull)
                SDL_Delay(10);
            done = 1;
        }
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        if (in.have_frame)
            SDL_RenderTexture(ren, in.tex, NULL, NULL);
        SDL_RenderPresent(ren);
    }
out:
    if (in.audio)
        SDL_DestroyAudioStream(in.audio);
    if (in.tex)
        SDL_DestroyTexture(in.tex);
    if (ren)
        SDL_DestroyRenderer(ren);
    if (win)
        SDL_DestroyWindow(win);
    if (plm)
        plm_destroy(plm);
    SDL_Quit();
    return rc;
}

int dah_intro_run(void)
{
    const char *e = getenv("DAH_INTRO");
    pid_t pid;
    int st;

    if ((e && e[0] == '0') || getenv("RECOMP_HEADLESS") ||
        (!getenv("WAYLAND_DISPLAY") && !getenv("DISPLAY")))
        return 0;
    fflush(NULL);
    pid = fork();
    if (pid < 0)
        return 0;                       /* no intro, game still starts */
    if (pid == 0)
        _exit(intro_play());
    while (waitpid(pid, &st, 0) < 0)
        ;
    return (WIFEXITED(st) && WEXITSTATUS(st) == 2) ? 2 : 0;
}

#else   /* built without ffmpeg: no intro */

int dah_intro_run(void) { return 0; }

#endif
