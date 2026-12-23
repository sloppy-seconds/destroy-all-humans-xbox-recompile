// Which of several sounds or thoughts comes next (readable C: src/readable/sounds.c and
// rng.c, shadow-verified).
//
// The game's generator (0x0D4290 on the shared one at 0x278A58): a linear step whose
// 16-bit halves are swapped, taken modulo the count. A cue picks its sound by its mode
// (0x0D17F0); the no-repeat mode, and the mind read's thoughts (0x097200), keep a mask
// of the entries played and pick at random among the rest (0x096CF0).

/** the game's random number generator */
export class GameRng {
  state: number;
  constructor(seed = (Date.now() ^ 0x5eed1234) >>> 0) { this.state = seed >>> 0; }
  /** the step every draw makes (rng.c rng_step) */
  step(): number {
    let s = (Math.imul(this.state, 0x00922bed) + 0x25) >>> 0;
    s = ((s >>> 16) | (s << 16)) >>> 0;
    this.state = s;
    return s;
  }
  /** 0x0D4290: an integer in [0, n); 0 when n is 0 */
  below(n: number): number {
    const s = this.step();
    return n > 0 ? s % n : 0;
  }
  /** 0x0D42C0: a float in [0, 1], the state as unsigned times 2^-32, rounded to single
   *  (rng.c rng_unit, shadow-verified) */
  unit(): number { return Math.fround(this.step() * 2 ** -32); }
}

/** the no-repeat state: a mask of the entries played, and the last one picked */
export interface Played { played: number; last: number }

/** 0x096CF0: one of `count` entries not yet played, at random; marks it played. Once
 *  all are, only the last one picked stays marked, so none plays twice in a row. */
export function pickUnplayed(st: Played, count: number, rng: GameRng): number {
  const all = ((1 << (count & 31)) - 1) >>> 0;
  let free = (~st.played & all) >>> 0, left = 0;
  for (let v = free; v; v = (v & (v - 1)) >>> 0) left++;
  if (left === 0) { left = count - 1; st.played = (1 << (st.last & 31)) >>> 0; }
  const draw = rng.below(left);
  free = (~st.played & all) >>> 0;
  for (let k = draw; k > 0; k--) free = (free & (free - 1)) >>> 0;
  const bit = free & -free;              // the lowest one left
  st.played = (st.played | bit) >>> 0;
  const i = bit ? 31 - Math.clz32(bit) : 0;
  st.last = i;
  return i;
}

export const MODE_RANDOM = 0, MODE_IN_ORDER = 1, MODE_NO_REPEAT = 2;

/** 0x0D17F0: the entry a cue plays this time, by its mode; `st.last` is the original's
 *  +0x0C (the next in order, or the last without repeats) */
export function cuePick(st: Played, count: number, mode: number, rng: GameRng): number {
  if (count <= 1) return 0;
  switch (mode) {
    case MODE_RANDOM: return rng.below(count);
    case MODE_IN_ORDER: { const i = st.last; st.last = (st.last + 1) & 0xff; if (st.last === count) st.last = 0; return i; }
    case MODE_NO_REPEAT: return pickUnplayed(st, count, rng);
    default: return 0;
  }
}
