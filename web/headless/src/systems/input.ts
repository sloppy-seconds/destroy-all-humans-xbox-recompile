// The pads, as the game reads them (`gui.input` polled bindings). docs/lua-api.md,
// "Input".
//
// The game keeps one 0x248-byte device per port at [0x258544]. Once a frame 0x0FF520
// reads the port's XInput state and updates it:
// * 16 buttons, 0x14 bytes each from +0x0C: pressed (+0x0C), value (+0x10), repeat
//   time (+0x14), event-disable time (+0x18). Which pad input each one reads is the
//   table at 0x258478 (8 bytes each: analog?, threshold, mask or analog slot), see
//   BUTTONS. A digital button's value is 1 while held. An analog one's is byte/255
//   once the byte exceeds 255 / threshold (integer division), else 0.
// * Events, at most 10 a frame (+0x17C count): press (2) when a button goes down,
//   repeat (3) 500 ms after and then every 100 ms while held, release (4); the d-pad
//   buttons also post 5..8 on press. No press or repeat while the button's
//   event-disable time (counted down by the frame's dt) is above 0.0001.
// * 4 axes, 0x0C bytes each from +0x14C: value, then last frame's. raw / 32767; inside
//   +/-0.25 it reads 0, outside it is (v -/+ 0.25) * 4/3, clamped to [-1, 1].
//
// Bindings (port is 1-based; the dispatchers subtract 1, 0x100AC0 and siblings):
// GetAxis(port, axis) the axis value; GetAnalog(port, button) the value;
// GetDigital(port, button) the pressed flag; GetConnected(port) whether a device is
// open. SetEventDisableTime(port, button, seconds) sets +0x18 (0x0FF220).
//
// Access (0x100B80 SetAccess, 0x100BD0 GetAccess, 0x100940 ClearAccess): a list at
// [0x258474] from a name's CRC to a port, which the scripts use to remember which
// pad plays. GetAccess of a name not listed answers nil
// (0x0FEF00 finds no entry; the scripts test it with `not`).
// The title screen stores the pad START was pressed on; a level entered directly
// (the headless engine's usual case) gets port 1 under the name CRC 0x590E4150 (read by the scripts as the playing pad), the pad the
// route and the keyboard drive. That seed is this engine's, not the game's.
import { lbool, type Value } from "../vm.ts";
import { num, str, type Impl, type System } from "../system.ts";
import { stringCrc } from "../crc.ts";

/** One XInput gamepad state: wButtons, the 8 analog bytes (A B X Y Black White LT RT),
 *  and the thumbs LX LY RX RY (int16, +Y up). */
export interface RawPad { buttons: number; analog: number[]; sticks: number[] }
export const NEUTRAL: RawPad = { buttons: 0, analog: [0, 0, 0, 0, 0, 0, 0, 0], sticks: [0, 0, 0, 0] };

/** 0x258478: per button, [analog, threshold, digital mask or analog slot] */
export const BUTTONS: readonly (readonly [boolean, number, number])[] = [
  [true, 8, 0], [true, 8, 1], [true, 8, 2], [true, 8, 3],        // A B X Y
  [false, 0, 0x10], [false, 0, 0x20],                            // START BACK
  [true, 8, 4], [true, 8, 5],                                    // Black White
  [false, 0, 0x01], [false, 0, 0x02], [false, 0, 0x04], [false, 0, 0x08], // d-pad U D L R
  [false, 0, 0x40], [false, 0, 0x80],                            // stick clicks
  [true, 2, 6], [true, 2, 7],                                    // LT RT
];

export const EVENT_PRESS = 2, EVENT_REPEAT = 3, EVENT_RELEASE = 4;
export interface PadEvent { port: number; type: number; button: number }

const f32 = Math.fround;
const DEAD = f32(0.25), GAIN = f32(4 / 3), SCALE = f32(3.0518509447574615e-05);

export function axisValue(raw: number): number {
  const v = f32(raw * SCALE);
  if (v > DEAD) return Math.min(1, Math.max(-1, f32((v - DEAD) * GAIN)));
  if (v < -DEAD) return Math.min(1, Math.max(-1, f32((v + DEAD) * GAIN)));
  return 0;
}

interface Button { pressed: boolean; value: number; repeatAt: number; disable: number }

export class Device {
  connected = false;
  readonly buttons: Button[] = BUTTONS.map(() => ({ pressed: false, value: 0, repeatAt: 0, disable: 0 }));
  readonly axes = [0, 0, 0, 0];
  readonly lastAxes = [0, 0, 0, 0];
  events: PadEvent[] = [];
  readonly port: number;
  constructor(port: number) { this.port = port; }

  /** 0x0FF520: one frame. `ms` is the engine's millisecond clock (0x0D83E0). */
  update(p: RawPad, dt: number, ms: number): void {
    this.events = [];
    const post = (type: number, button: number) => {
      if (this.events.length < 10) this.events.push({ port: this.port, type, button });
    };
    BUTTONS.forEach(([analog, thr, src], i) => {
      const b = this.buttons[i];
      b.disable = Math.max(0, f32(b.disable - dt));
      let value = 0;
      if (!analog) value = (p.buttons & src) !== 0 ? 1 : 0;
      else if (thr !== 0 && Math.floor(255 / thr) < (p.analog[src] ?? 0)) value = f32((p.analog[src] ?? 0) * f32(1 / 255));
      const down = value !== 0;
      if (down && b.disable < 0.0001) {
        if (!b.pressed) {
          post(EVENT_PRESS, i);
          b.repeatAt = ms + 500;
          if (i >= 8 && i <= 11) post(i - 3, i);   // d-pad: 5..8
        } else if (b.repeatAt !== 0 && b.repeatAt < ms) {
          post(EVENT_REPEAT, i);
          b.repeatAt += 100;
        }
      } else if (!down && b.pressed) {
        post(EVENT_RELEASE, i);
      }
      b.pressed = down;
      b.value = value;
    });
    for (let a = 0; a < 4; a++) {
      this.lastAxes[a] = this.axes[a];
      this.axes[a] = axisValue(p.sticks[a] ?? 0);
    }
  }
}

/** What drives the pads: the state of `port` (0-based) at engine frame `frame`, or
 *  undefined for no device on that port. */
export type PadSource = (port: number, frame: number) => RawPad | undefined;

export class Input implements System {
  readonly name = "input";
  readonly devices = [0, 1, 2, 3].map((p) => new Device(p));
  source: PadSource | undefined;
  private ms = 0;
  /** name CRC -> port (1-based, as the scripts pass it) */
  readonly access = new Map<number, number>();

  constructor(source?: PadSource) {
    this.source = source;
    if (source) this.access.set(0x590E4150, 1);
    // a pad is connected from the start, before the first frame's poll
    for (const d of this.devices) d.connected = source?.(d.port, 0) !== undefined;
  }

  /** before the frame's scripts run */
  poll(frame: number, dt: number): void {
    this.ms += dt * 1000;
    for (const d of this.devices) {
      const p = this.source?.(d.port, frame);
      d.connected = p !== undefined;
      d.update(p ?? NEUTRAL, dt, Math.floor(this.ms));
    }
  }

  private dev(port: Value): Device | undefined {
    const n = num(port);
    return n === undefined ? undefined : this.devices[Math.trunc(n) - 1];
  }

  bindings(): Record<string, Impl> {
    const idx = (v: Value) => Math.trunc(num(v) ?? 0);
    return {
      "gui.input.GetAxis": (a) => [this.dev(a[0])?.axes[idx(a[1])] ?? 0],
      "gui.input.GetAnalog": (a) => [this.dev(a[0])?.buttons[idx(a[1])]?.value ?? 0],
      "gui.input.GetDigital": (a) => [lbool(!!this.dev(a[0])?.buttons[idx(a[1])]?.pressed)],
      "gui.input.GetConnected": (a) => [lbool(!!this.dev(a[0])?.connected)],
      "gui.input.SetAccess": (a) => { this.access.set(stringCrc(str(a[0]) ?? ""), idx(a[1])); return []; },
      "gui.input.GetAccess": (a) => [this.access.get(stringCrc(str(a[0]) ?? ""))],
      "gui.input.ClearAccess": (a) => { this.access.delete(stringCrc(str(a[0]) ?? "")); return []; },
      "gui.input.SetEventDisableTime": (a) => {
        const b = this.dev(a[0])?.buttons[idx(a[1])];
        if (b) b.disable = f32(num(a[2]) ?? 0);
        return [];
      },
    };
  }
}

/** A route file (tools/routes/*.txt, the format of src/dah_route.c): steps of
 *  `<loops> <buttons> [lx ly rx ry]`, buttons '-' or '+'-joined names. The pad's
 *  state at route loop n; neutral after the last step. */
export function parseRoute(text: string): (loop: number) => RawPad {
  const names: Record<string, [number, number]> = {
    UP: [0x01, -1], DOWN: [0x02, -1], LEFT: [0x04, -1], RIGHT: [0x08, -1], START: [0x10, -1],
    BACK: [0x20, -1], LS: [0x40, -1], RS: [0x80, -1], A: [0, 0], B: [0, 1], X: [0, 2], Y: [0, 3],
    BLACK: [0, 4], WHITE: [0, 5], LT: [0, 6], RT: [0, 7],
  };
  const steps: { end: number; pad: RawPad }[] = [];
  let at = 0;
  for (const raw of text.split("\n")) {
    const line = raw.replace(/#.*/, "").trim();
    if (!line) continue;
    const [loops, buttons = "-", ...sticks] = line.split(/\s+/);
    const pad: RawPad = { buttons: 0, analog: [0, 0, 0, 0, 0, 0, 0, 0], sticks: [0, 0, 0, 0] };
    if (buttons !== "-") for (const n of buttons.split("+")) {
      const m = names[n.toUpperCase()];
      if (!m) throw new Error(`route: unknown button ${n}`);
      if (m[1] >= 0) pad.analog[m[1]] = 255; else pad.buttons |= m[0];
    }
    sticks.slice(0, 4).forEach((s, i) => { pad.sticks[i] = Math.trunc(Number(s)) || 0; });
    at += Number(loops);
    steps.push({ end: at, pad });
  }
  return (loop) => steps.find((s) => loop < s.end)?.pad ?? NEUTRAL;
}
