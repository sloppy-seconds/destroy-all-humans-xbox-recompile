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
// The game's records (a probe on 0x0898E0, tools/routes/farm_from_title.txt; with the
// player's saves for Load, with an empty DAH_SAVE_DIR for New Game's Save). Each step
// is one poll: the game's work is done by the time the next poll comes, so the model
// is a list of records per operation, not a duration.
// * Boot, Index: done at the first poll, result 1, no message.
// * Load(slot): working (0x22E998, 800 ms), then done. A good load replaces the
//   progress with the slot's save (0x0898E0: reset, the header, the block read).
// * Save: working (0x22EA44, 1100 ms), working (0 ms), then a question (0x22E9F8 with
//   one answer, 0x22EB1C); after the answer, done, result 1. The save file itself is
//   not written here.

export const KIND_WORKING = 1, KIND_QUESTION = 2, KIND_BOOT = 3, KIND_INDEX = 4, KIND_SAVE = 5, KIND_LOAD = 6;

/** engine strings the records point at */
export const LOAD_MESSAGE = "#gui.progress.xbox.load.success";     // 0x22E998
export const SAVE_WRITING = "#gui.progress.xbox.save.writing";     // 0x22EA44
export const SAVE_DONE = "#gui.progress.xbox.save.successmanual";  // 0x22E9F8
export const CONTINUE = "#gui.common.continue_oneword";            // 0x22EB1C

export interface FlowRecord {
  kind: number; result: number;
  message: string | undefined; number: number; text1: string | undefined; text2: string | undefined;
  delay: number;
}

const rec = (kind: number, result = 0, message?: string, delay = 0, text1?: string): FlowRecord =>
  ({ kind, result, message, number: 0, text1, text2: undefined, delay });

export class StorageFlow {
  record: FlowRecord = rec(0);
  /** the records still to come for the running operation; "answer" waits for SetAnswer */
  private steps: (FlowRecord | "answer" | (() => FlowRecord))[] = [];
  /** the slot's save file, for a load */
  slotFile: (slot: number) => Uint8Array | undefined = () => undefined;
  /** apply a good load (the progress store) */
  onLoad: (file: Uint8Array) => void = () => {};

  boot(): void { this.steps = [rec(KIND_BOOT, 1)]; }
  index(): void { this.steps = [rec(KIND_INDEX, 1)]; }
  load(slot: number): void {
    this.steps = [rec(KIND_WORKING, 0, LOAD_MESSAGE, 800), () => {
      const f = this.slotFile(slot);
      if (f) this.onLoad(f);
      return rec(KIND_LOAD, f ? 1 : 0);
    }];
  }
  save(_slot: number): void {
    this.steps = [rec(KIND_WORKING, 0, SAVE_WRITING, 1100), rec(KIND_WORKING, 0, SAVE_WRITING, 0),
      rec(KIND_QUESTION, 0, SAVE_DONE, 0, CONTINUE), "answer", rec(KIND_SAVE, 1)];
  }
  /** the player's answer (0-based); moves a waiting question on */
  answer(_n: number): void { if (this.steps[0] === "answer") this.steps.shift(); }

  /** the status record, as the class reads it on a poll */
  status(): FlowRecord {
    const s = this.steps[0];
    if (s === undefined || s === "answer") return this.record;
    this.steps.shift();
    this.record = typeof s === "function" ? s() : s;
    return this.record;
  }
}
