# Third-party references — what to trust, and how

The rule in `AGENTS.md` is *check the reference before writing a probe*. This file
records which references are good for what, and where each one is unreliable.

**Trust order for audio:** measured guest behaviour > `xbox_memory_layout.c` >
xemu > xboxdevwiki > `xbox.Rmd.md`.

## `references/xemu-src` — the device, already implemented

xemu plays this game, so its MCPX and audio code is working reference, not
speculation. You cannot port a device wholesale (it is a dynamic emulator: QOM
devices, PCI BAR dispatch, a real audio backend; we flat-map 4 GB), but
**per-register semantics** port cleanly, and that is exactly what the toolkit's
handshake tables carry.

```bash
grep -rn "<offset or bit name>" references/xemu-src/hw/xbox/mcpx/apu/ \
                                references/xemu-src/hw/audio/ \
                                references/xemu-src/hw/xbox/mcpx/aci.c
```

**Start there for any audio spin.** `hw/audio/ac97.c` holds the real bus-master
semantics (`CR_RR`, `reset_bm_regs`, `nabm_writeb`); `hw/xbox/mcpx/aci.c` gives the
address map (NABM at ACI+`0x100`, and `MKREGS(SO, SO_INDEX*16)` with `SO_INDEX=7`
puts `SO_CR` at `0x7B`, so guest `0xFEC0017B` is the SPDIF channel's control
register). One lookup there settled in minutes what probing had not.

The same discipline applies on the GPU side: `hw/xbox/nv2a/` is where surface,
PFIFO and DMA framing rules live, and several of our fixes were read off it.

**Caveats so it is not over-trusted:** only 4 of 8 bus-master channels are wired
(`PI`/`PO`/`MC`/`SO`), `aci.c` has a commented-out BAR block and a `// FIXME`
vmstate, and `DEBUG_AC97` is compiled off. A register xemu does not model is not
evidence the register does not matter.

**Reference material is not a fix we applied.** A deposit-time `CR_RR` change was
once landed on the strength of "the intro played after I made it" with no control
run; the control showed the CPU rasterizer never needed it, and it was reverted.
See `docs/boot-freeze-bink-audio.md` § *Correction*. If an AC'97 spin reappears,
diagnose it fresh -- do not treat the archived change (`archive/ac97-unverified`)
as the answer.

## `references/xbox.Rmd.md` — architecture, not registers

A well-written community architecture explainer, saved 2026-12-01. It is **not** a
hardware reference and must not be quoted as gospel: it has no MMIO offsets, no bit
definitions, and its register-level claims are absent rather than wrong. Its value
is that it names the *hardware blocks and their responsibilities*, which is exactly
the layer where we keep choosing the wrong one to fix. Cross-check any claim it
makes against `xbox_memory_layout.c` comments or `references/xemu-src`.

It is also the cheapest confirmation that MCPX is a rebadged nForce MCP, which is
why the audio controller's bus-mastering registers follow the Intel ICH AC'97
nAABM layout rather than anything Microsoft-invented.

Go to it for the *block split*: the APU "is responsible for processing audio data,
but can't output sound directly"; that is the **Audio Controller Interface (ACI)**,
which "reads audio data from RAM" and outputs PCM. i.e. APU and AC'97 are two
devices, and a spin in one is not a bug in the other.

## xboxdevwiki.net — `APU`, `DSP`, `ACI`

https://xboxdevwiki.net has real register-level pages, and it is the only
third-party source that names the ACI channel bases. Also **not gospel**: the APU
page is littered with `[FIXME]` and `[citation needed]`, and the DSP page says of
itself *"This section is very incomplete and not much was tested on hardware
either"*.

What it gets right that we had only inferred:

- **`/ACI`**: the Xbox ACI "provides AC97", is "similar to the **AMD-768 ACI**, but
  it is accessed through **MMIO** instead" — which is exactly why it sits in our
  `0xFEC00000` aperture rather than in PCI IO space. Register addresses it lists:
  **`0x110` PCM** and **`0x170` SPDIF**. So a control byte at `0xFEC0017B` is
  `0x170 + 0x0B` = the **SPDIF** channel, and the channel table the title walks
  (`0x10`, `0x70`, … at guest `0x20A158`) is PCM and SPDIF, not three PCM channels.
  The AMD-768 datasheet (archived link on that page) is the authority for the
  control/status bit definitions.
- **`/ACI`**: "AC97 is only used to receive buffers from the APU" — one-way. It is
  not the owner of the audio pipeline, so an ACI spin is a missing acknowledge, not
  a missing device.
- **`/APU`**: "The APU does only audio-processing but no audio output. Hence, one of
  the DSPs typically uses programmable DMA to transfer the finished audio to system
  memory, where it can be read by other components (such as AC97)." Confirms the
  chain our stubbed GP/EP short-circuits.

Useful tooling it links: `JayFoxRox/xbox-tools` `python-scripts/aci.py` (dump ACI
registers and AC97 input buffers) and the APU register / voice buffer scripts —
better reference for "what does real hardware put here" than reading xemu alone.

## The reference project's own limits

`references/.../work/dah-recomp/INTERNAL_BRINGUP.md` records what the reference
project actually achieved — "interactive main menu at 30 FPS: **not yet
achieved**", "never menu evidence". Read it before treating their README as a
solved problem.

## The tell that the answer is written down

Disassembly and probes are for what the docs do not cover, not for what has not
been looked up yet. Two tells that the answer is written down somewhere: a probe
returns something physically impossible — a store to a writable page that reads
back zero — or the symptom is one a title would only hit if the runtime were doing
something it knows not to do.

## Toolkit docs per symptom (moved from AGENTS.md)

| doc | would have answered |
| --- | --- |
| `technical/lessons-learned.md` | read before any GPU or kernel work |
| `technical/d3d8ltcg-device-context.md` | the fence wait (`D3D_BlockOnTime`) is meant to be **replaced**, not wrapped; bounded at 250 ms |
| `technical/pushbuffer-executor.md` | fence and semaphore, `set_semaphore_target`, the contiguous window |
| `technical/register-model.md` | where NV2A register state actually lives |
| `technical/memory-layout.md` | apertures, mirrors, the contiguous window |
| `technical/xemu-debugging.md` | hardware watchpoints against real hardware |
| `xbox_memory_layout.c` tables | `NV2A_ACK` / `NV2A_IDLE` / PFIFO `DMA_PUT→GET`: the sanctioned fix for a GPU handshake spin |

## Audio counters (moved from AGENTS.md)

**Audio counters:** `RECOMP_AUDIO_HOST=1` (or `RECOMP_APU_TRACE`) prints
`[AUDIO-HOST]` once a second. Those fields are **cumulative** — read the delta
between lines, never a single snapshot. `pending_ms` negative means the device
still has data; positive and climbing means it is running dry.
