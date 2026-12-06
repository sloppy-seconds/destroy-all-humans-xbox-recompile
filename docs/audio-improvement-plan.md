# Audio improvement plan

Written 2026-12-05, after the crackle fixes (session log entries 45-47). Status:
**not started**. The audio is clean (no silent slices, 0 host starves over 150 s at
the farm) but not faithful. This is the work that remains, smallest first.

## Where audio stands

The toolkit's APU pipeline has three stages:

```
voices (VP, emulated) -> 32 mixbins -> GP (stub) -> EP (stub) -> device
```

- **VP (voice processor)**: emulated. It decodes, resamples, filters and applies
  volume, then adds each voice into up to 8 mixbins. The per-voice dumps are
  clean (`RECOMP_APU_VOICE_DUMP=all`).
- **GP (global processor)**: a DSP56300 that runs the game's effects image
  (`DownloadEffectsImage`): reverb, submixes, the downmix to speaker channels.
  It isn't emulated. Two stand-ins cover for it: the doorbell ack, and a
  mixdown in `third_party/xboxrecomp/src/apu/apu_dsp.c` that sends every
  even-numbered bin to the left channel and every odd-numbered bin to the right.
- **EP (encode processor)**: final output formatting, including Dolby Digital
  for the optical port. It isn't emulated. The boot-marker stand-in (toolkit
  `ad141c0`) stops DirectSound rebooting it. It adds nothing audible for
  stereo out, so it **does not need emulating**.

What the even/odd mixdown gets wrong, from the `[APU-VSTAT]` lines of a 100 s
farm run (`RECOMP_APU_TRACE=1`):

| voices | bins | what happens now |
|---|---|---|
| 68 (stream, music/speech) | 0/1 | correct: left/right |
| 69-72 (one-shots) | 2/0 | **both on the left only**. Bin 2 is probably the centre channel |
| 64-67 | 0/1, 8/9, 16/17, 24/25 | silent (rms 0) in that run; the routing suggests effect sends |
| others | 8/9 and up | probably effect sends (reverb input), **mixed in dry at full level** |

The bin meanings above are inferred from the routing patterns. They still have
to be confirmed (step 1).

## Step 1: confirm what each mixbin means (research, about 1 h)

- **Sources:** XDK DirectSound headers or documentation in `references/` (the
  `DSMIXBIN_*` constants and the default speaker configuration), then
  xboxdevwiki.
- **Clean-room rule:** do not take this from xemu's source. xemu can still be
  used as a black box to listen to.
- **Record:** a table of bin → meaning (front L/R, centre, LFE, rear L/R,
  crosstalk, I3DL2 reverb send, FX sends) in this file.
- **Check against the title:** which bins it actually uses. Count voice-frames
  per bin over a farm run; the `[APU-BIN]` counter described in `apu_dsp.c` was
  built for exactly this.

## Step 2: a proper stereo downmix (small, about 1-2 h)

Replace the even/odd sum in `mcpx_apu_dsp_frame` (`apu_dsp.c`) with a mapping
built from the step 1 table:

- front L/R → L/R
- centre → both channels at −3 dB (×0.707)
- LFE → both channels, attenuated (or dropped; decide by ear)
- rear L/R → L/R, possibly at −3 dB
- effect sends (reverb/FX inputs) → **left out of the dry mix**, since on
  hardware they feed the GP's effects, not the speakers

Also apply the submix headroom the title sets (`SetMixBinHeadroom` writes; the VP
already reads `submix_headroom`), so the output level is right.

- **Fallback:** keep the old behaviour behind an environment switch, like
  `RECOMP_APU_MIXDOWN_ALL=0`.
- **Toolkit branch:** the change goes on `feat/d3d-swmethod-hook`. Other titles
  that use the toolkit get it too, so keep the mapping to the XDK's standard
  bins, not something specific to this game.

**Verify:**
- Record with `RECOMP_AUDIO_WAV` and compare the L/R balance of a one-shot that
  used to be left-only (voices 69-72). Expect it centred.
- Compare overall level against the old mixdown: expect quieter, with no dry
  reverb sends doubling sounds up.
- Listen to the same spot in xemu as the black-box reference: the menu, then
  the farm at 150 s.

## Step 3: a simple reverb stand-in (optional, medium, about half a day)

With the sends left out, nothing is reverberated. The cheap middle ground is a
small generic reverb (Schroeder/Freeverb-style, written from scratch) fed by the
reverb-send bins and mixed back in at a modest level.

- Not faithful: the title's I3DL2 parameters (room size, decay) live in the GP
  image and are invisible to us. A possible refinement is to read the I3DL2
  parameters DirectSound is given (`SetI3DL2Listener` and similar) and map them
  onto the stand-in.
- Off by default until someone judges it by ear against xemu.

## Step 4: GP emulation (large, days; only if steps 2-3 aren't enough)

Run the game's own effects image on an interpreted DSP56300.

- **Clean-room:** written from Motorola's DSP56300 family manual, not from
  xemu's `dsp` code.
- **Scope:** the instruction set the effects image actually uses. A first task
  is to disassemble the image (captured from guest memory after
  `DownloadEffectsImage`) and list its opcodes.
- **Also needed:** the GP's DMA (how it loads code and moves data through
  scratch memory), the mixbin buffers as GP memory, and the real doorbell
  handshake. That would replace the doorbell-ack stand-in and the downmix.
- **Cost:** it must keep up with real time. On hardware the GP is a ~160 MHz
  DSP; an interpreter needs some multiple of that in host CPU, on a frame
  thread that also competes with the game. Measure early with a simple loop
  benchmark before committing to it.
- **Payoff:** the title's real reverb and effects, mixed exactly as designed.

## Smaller items found along the way

- **Latency:** the device queue is 85 ms (`src/main.c`, `RECOMP_AUDIO_BUF_COUNT=8`).
  Since the EP fix there are 0 starves at that depth. Try 6 buffers (64 ms) and
  4 (43 ms); if they stay clean over 300 s, lower the default and the audio
  lags the picture less.
- **Sequencer wait:** `RECOMP_APU_SEQ_HOLD_MS` defaults to 50 ms. Now that the EP
  reboot is gone, the remaining stops are the short SSL-routine ones. Measure
  the longest remaining stop and decide whether 50 ms is still the right margin.
- **Resampler quality:** stream voice 68 plays at rate 1.088 (44.1 kHz source
  into 48 kHz). Check which interpolation the VP uses. If it is linear, a
  better filter may remove some high-frequency harshness.
- **Analysis scripts:** the click, silent-block and per-voice discontinuity
  scans used for entries 45-46 live in the session scratchpad. Move them into
  `tools/` (`tools/audio_check.py`, using `.venv/bin/python`, stdlib only) so
  every audio change can be checked the same way: % silent 32-sample blocks,
  host starves, clicks per voice.

## How to measure (for any of the above)

All runs are headless via `tools/gpu_shots.sh` with `EXTRA_ENV`. State the
observation window with every result.

| what | how |
|---|---|
| exactly what the device is given | `RECOMP_AUDIO_WAV=/path/mix.wav` |
| silence the device inserted | `RECOMP_AUDIO_HOST=1` → `[AUDIO-HOST] starve` lines |
| each voice before mixing | `RECOMP_APU_VOICE_DUMP=all RECOMP_APU_VOICE_DUMP_FILE=/path/v` (int16 stereo raw) |
| per-voice routing, volume, rate | `RECOMP_APU_TRACE=1` → `[APU-VSTAT]` once a second |
| one voice alone | `RECOMP_APU_SOLO=<voice>` |
| the ear test | `pw-play mix.wav`; compare with xemu at the same spot |
