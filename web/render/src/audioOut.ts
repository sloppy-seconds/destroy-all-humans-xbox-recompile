// The game's sound, played by the browser. The APU runs inside the wasm game as it does
// natively; every block it hands to its output device is also copied into a ring in guest
// memory (tools/wasm/boot_stubs.c, s_web_audio: u32 w, r, rate, size, then size frames of
// interleaved stereo s16). An AudioWorklet reads that ring straight from the shared memory
// and advances r; while it does, the game paces its APU from r, so the audio clock is the
// device's clock, as a real device is natively.
//
// Browsers start sound only after a click or a key press on the page, so the context is
// created at once and resumed on the first of those.

const WORKLET = `
class DahSpeaker extends AudioWorkletProcessor {
  constructor(o) {
    super();
    const { buffer, at } = o.processorOptions;
    this.hdr = new Int32Array(buffer, at, 4);          // w, r, rate, size
    this.size = Atomics.load(this.hdr, 3) >>> 0;
    this.data = new Int16Array(buffer, at + 16, this.size * 2);
    this.under = 0; this.played = 0; this.peak = 0; this.resyncs = 0;
    this.cap = null; this.capAt = 0;
    this.port.onmessage = (e) => {
      if (e.data && e.data.capture) { this.cap = new Int16Array(Math.round(e.data.capture * sampleRate) * 2); this.capAt = 0; return; }
      this.port.postMessage({ under: this.under, played: this.played, peak: this.peak, resyncs: this.resyncs });
      this.peak = 0;
    };
  }
  process(_in, outs) {
    const out = outs[0], L = out[0], R = out[1] ?? out[0], n = L.length;
    const w = Atomics.load(this.hdr, 0) >>> 0;
    let r = Atomics.load(this.hdr, 1) >>> 0;
    let held = (w - r) >>> 0;
    // further behind than any queue the game keeps: sound was off while the game ran on
    // (not started, a hidden tab); start again just behind the newest samples
    if (held > 8192) { if (this.played > 0) this.resyncs++; r = (w - 2048) >>> 0; held = 2048; }
    const take = held < n ? held : n;
    const mask = this.size - 1;
    for (let i = 0; i < take; i++) {
      const k = ((r + i) & mask) * 2;
      L[i] = this.data[k] / 32768;
      R[i] = this.data[k + 1] / 32768;
    }
    for (let i = take; i < n; i++) { L[i] = 0; R[i] = 0; }
    if (take < n && this.played > 0) this.under++;
    this.played += take;
    for (let i = 0; i < n; i++) { const a = Math.abs(L[i]); if (a > this.peak) this.peak = a; }
    if (this.cap) {
      for (let i = 0; i < n && this.capAt < this.cap.length; i++, this.capAt += 2) {
        this.cap[this.capAt] = L[i] * 32768; this.cap[this.capAt + 1] = R[i] * 32768;
      }
      if (this.capAt >= this.cap.length) { this.port.postMessage({ wav: this.cap }, [this.cap.buffer]); this.cap = null; }
    }
    Atomics.store(this.hdr, 1, (r + take) | 0);
    return true;
  }
}
registerProcessor("dah-speaker", DahSpeaker);
`;

export class AudioOut {
  private ctx: AudioContext | null = null;
  private node: AudioWorkletNode | null = null;
  private under = 0;
  private resyncs = 0;
  private played = 0;
  private peak = 0;
  /** called with what was played, interleaved stereo s16 at 48 kHz, after capture() */
  onCapture?: (pcm: Int16Array) => void;
  /** "waiting for a click or key", "playing", "suspended", or why it failed */
  state = "off";

  /** `memory` is the game's shared wasm memory, `at` the ring's address in it */
  async start(memory: ArrayBufferLike, at: number): Promise<void> {
    try {
      this.ctx = new AudioContext({ sampleRate: 48000, latencyHint: "interactive" });
      const url = URL.createObjectURL(new Blob([WORKLET], { type: "text/javascript" }));
      await this.ctx.audioWorklet.addModule(url);
      URL.revokeObjectURL(url);
      this.node = new AudioWorkletNode(this.ctx, "dah-speaker", {
        numberOfInputs: 0,
        outputChannelCount: [2],
        processorOptions: { buffer: memory, at },
      });
      this.node.port.onmessage = (e) => {
        if (e.data.wav) { this.onCapture?.(e.data.wav as Int16Array); return; }
        this.under = e.data.under; this.resyncs = e.data.resyncs; this.played = e.data.played; this.peak = Math.max(this.peak, e.data.peak);
      };
      this.node.connect(this.ctx.destination);
      const resume = () => { void this.ctx?.resume(); };
      for (const ev of ["pointerdown", "keydown", "touchstart"]) addEventListener(ev, resume, { capture: true });
      this.ctx.onstatechange = () => this.update();
      this.update();
    } catch (e) {
      this.state = `failed: ${(e as Error).message}`;
    }
  }

  private update(): void {
    const s = this.ctx?.state;
    this.state = s === "running" ? "playing" : s === "suspended" ? "click or press a key for sound" : String(s);
  }

  /** underruns the worklet has seen once sound began (silence padded in), the times it
   *  jumped ahead to the newest samples after falling far behind (a hidden tab), the frames
   *  it has played and the loudest sample since the last call (0..1); refreshed on each
   *  call, so a call reads the worklet's previous answer */
  stats(): { underruns: number; resyncs: number; played: number; peak: number } {
    this.node?.port.postMessage(0);
    const r = { underruns: this.under, resyncs: this.resyncs, played: this.played, peak: this.peak };
    this.peak = 0;
    return r;
  }

  /** record the next `seconds` of what is played; the result goes to onCapture */
  capture(seconds: number): void { this.node?.port.postMessage({ capture: seconds }); }

  /** the context's output latency in ms, where the browser reports it */
  latencyMs(): number | null {
    const c = this.ctx;
    if (!c) return null;
    const l = (c.baseLatency ?? 0) + ((c as AudioContext & { outputLatency?: number }).outputLatency ?? 0);
    return l > 0 ? l * 1000 : null;
  }
}
