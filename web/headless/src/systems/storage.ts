// The storage flow behind the front end's save screens: the manager 0x089A10 returns
// (status: its vtable +0x10, read through 0x0898E0), driven by the native GUI class
// HUD::Progression (gui.ts; vtable 0x22AD38, readable C: src/readable/progression.c).
//
// A request (Boot 0x089740, Index 0x089890, Load(slot) 0x0897E0, Save 0x089750,
// SetAnswer 0x089800) starts an operation; the class polls the status record
// {kind, result, message, number, two more strings, delay ms}. Kinds 3..6 are Boot,
// Index, Save and Load finishing (result 1: proceed, else abort); 2 asks the player a
// question; anything else is "still working", polled again after the delay.
//
// From the game's records on tools/routes/farm_from_title.txt (a probe on 0x0898E0):
// * Boot, Index: finished at the next poll, result 1, no message.
// * Load(slot): next poll kind 1 with the message key at 0x22E998 and an 800 ms delay;
//   finished (kind 6, result 1) at the fifth poll after that, so between 3.2 and 4.0 s
//   after the request: LOAD_MS is inside that window. A good load replaces the progress
//   with the slot's save (0x0898E0: reset, the header into the store, the block read).
// * Save: not on a traced route. Here it finishes at the next poll with result 1
//   (assumed, not traced) and writes nothing.

export const LOAD_MS = 3600;
/** 0x22E998, the message the load shows while it reads */
export const LOAD_MESSAGE = "#gui.progress.xbox.load.success";

export const KIND_WORKING = 1, KIND_QUESTION = 2, KIND_BOOT = 3, KIND_INDEX = 4, KIND_SAVE = 5, KIND_LOAD = 6;

export interface FlowRecord {
  kind: number; result: number;
  message: string | undefined; number: number; text1: string | undefined; text2: string | undefined;
  delay: number;
}

const DONE = (kind: number): FlowRecord => ({ kind, result: 1, message: undefined, number: 0, text1: undefined, text2: undefined, delay: 0 });

export class StorageFlow {
  record: FlowRecord = { kind: 0, result: 0, message: undefined, number: 0, text1: undefined, text2: undefined, delay: 0 };
  private op: { kind: number; at: number; slot: number } | undefined;
  /** the slot's save file, for a load */
  slotFile: (slot: number) => Uint8Array | undefined = () => undefined;
  /** apply a good load (the progress store) */
  onLoad: (file: Uint8Array) => void = () => {};

  boot(now: number): void { this.op = { kind: KIND_BOOT, at: now, slot: -1 }; }
  index(now: number): void { this.op = { kind: KIND_INDEX, at: now, slot: -1 }; }
  load(slot: number, now: number): void { this.op = { kind: KIND_LOAD, at: now, slot }; }
  save(now: number): void { this.op = { kind: KIND_SAVE, at: now, slot: -1 }; }
  answer(_n: number): void { /* questions are not modelled: no traced route asks one */ }

  /** the status record, as the class reads it on a poll at engine time `now` (ms) */
  status(now: number): FlowRecord {
    const op = this.op;
    if (!op) return this.record;
    if (op.kind === KIND_LOAD) {
      if (now - op.at < LOAD_MS) {
        this.record = { kind: KIND_WORKING, result: 0, message: LOAD_MESSAGE, number: 0, text1: undefined, text2: undefined, delay: 800 };
        return this.record;
      }
      const f = this.slotFile(op.slot);
      this.record = f ? DONE(KIND_LOAD) : { ...DONE(KIND_LOAD), result: 0 };
      if (f) this.onLoad(f);
    } else {
      this.record = DONE(op.kind);
    }
    this.op = undefined;
    return this.record;
  }
}
