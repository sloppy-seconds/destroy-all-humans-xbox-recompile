// The game's fast maths, bit for bit: the table cosine and sine, the arccos, the angle
// of a 2-vector, and the vector helpers the targeting uses. Ported from the readable C
// (src/readable/vecmath.c, shadow-verified against the original).
//
// The title runs the x87 at single precision and the SSE helpers are single precision,
// so every operation rounds to a float: each step below is wrapped in `f`
// (Math.fround), one rounding per operation, in the original's order.

export const f = Math.fround;

export type V3 = [number, number, number];

const HALF_PI = f(1.5707963705062866);       // 0x3FC90FDB
const PI_F = f(3.1415927410125732);          // 0x40490FDB
const STEPS_PER_RADIAN = f(20.3718318939209); // 64/pi as stored, 0x41A2F983

const buf = new DataView(new ArrayBuffer(4));
export function bitsOf(x: number): number { buf.setFloat32(0, x, true); return buf.getUint32(0, true); }
export function floatOf(u: number): number { buf.setUint32(0, u >>> 0, true); return buf.getFloat32(0, true); }

/** 0x000D4390: the two tables the game fills at startup. cos(k * pi/64) for k = 0..32,
 *  the angle built as (pi/2 * 1/32) * k and rounded to a float; and acos(1 - g) for
 *  k = 0..63, g the float with bits ((k | 0x1C0) << 21). The game uses the x87's fcos
 *  and the C runtime's acos; the host's, rounded to a float, agree on all 97 entries
 *  (checked against the game's tables by tools/lockon-replay.ts). */
export const COS_TABLE: readonly number[] = (() => {
  const step = f(HALF_PI * 0.03125), t: number[] = [];
  for (let k = 0; k <= 32; k++) t.push(f(Math.cos(f(step * k))));
  return t;
})();
export const ACOS_TABLE: readonly number[] = (() => {
  const t: number[] = [];
  for (let k = 0; k < 64; k++) t.push(f(Math.acos(f(1 - floatOf(((k | 0x1c0) << 21) >>> 0)))));
  return t;
})();

/** cvttss2si: toward zero; out of range or NaN gives INT32_MIN */
function truncateToInt(v: number): number {
  if (!(v > -2147483648 && v < 2147483648)) return -2147483648;
  return Math.trunc(v) | 0;
}

/** 0x000D4420: cos by linear interpolation in a 128-step-per-turn table */
export function fastCos(angle: number): number {
  const t = COS_TABLE;
  const steps = f(angle * STEPS_PER_RADIAN);
  const magnitude = 0 > steps ? f(0 - steps) : steps;
  const step = truncateToInt(magnitude);
  const frac = f(magnitude - f(step));
  const rest = f(1 - frac);
  const within = step & 31;
  let a: number, b: number;
  if (step & 32) {
    const k = 32 - within;
    a = f(t[k - 1] * frac);
    b = f(rest * t[k]);
  } else {
    a = f(t[within] * rest);
    b = f(t[within + 1] * frac);
  }
  let value = f(a + b);
  if (((step >> 1) ^ step) & 32) value = f(0 - value);
  return value;
}

/** 0x000D44D0: sin(x) = cos(x - pi/2) */
export function fastSin(angle: number): number { return fastCos(f(angle - HALF_PI)); }

/** 0x000D4160 */
export function scalarSqrt(v: number): number { return f(Math.sqrt(v)); }

/** 0x000D4170: n / sqrt(v); v == 0 gives 2^20 */
export function scalarDivSqrt(n: number, v: number): number {
  if (v === 0) return 1048576;
  return f(n / scalarSqrt(v));
}

/** one Newton step on an approximate 1/sqrt(w) */
function refineRsqrt(r: number, w: number): number {
  return f(f(f(f(1 - f(f(r * r) * w)) * 0.5) + 1) * r);
}

/** 0x000D4520: arccos, clamped to [-1, 1] (NaN becomes -1) */
export function fastAcos(x: number): number {
  const v = x > -1 ? (x > 1 ? 1 : x) : -1;
  const m = 0 > v ? f(0 - v) : v;
  const u = f(1 - m);
  const w = f(f(u * 2) - f(u * u));
  const r = scalarDivSqrt(1, w);
  const ubits = bitsOf(u) & 0x7fffffff;
  let g: number, base: number, from: number;
  if (ubits < 0x38000000) {
    g = refineRsqrt(r, w); base = 0; from = 0;
  } else {
    const index = (ubits >>> 21) & 0x3f;
    g = r; base = ACOS_TABLE[index]; from = floatOf(((index | 0x1c0) << 21) >>> 0);
  }
  let result = f(f(f(u - from) * g) + base);
  if (0 > v) result = f(PI_F - result);
  return result;
}

/** 0x000D4660: arcsin(x) = acos(-x) - pi/2 */
export function fastAsin(x: number): number { return f(fastAcos(f(0 - x)) - HALF_PI); }

/** 0x000D4680: the angle of (x, y), in (-pi, pi] */
export function vec2Angle(x: number, y: number): number {
  const q = f(f(x * x) + f(y * y));
  const g = refineRsqrt(scalarDivSqrt(1, q), q);
  let angle = fastAcos(f(g * x));
  if (0 > f(g * y)) angle = f(0 - angle);
  return angle;
}

/** 0x000D4820: a - b */
export function vsub(a: readonly number[], b: readonly number[]): V3 {
  return [f(a[0] - b[0]), f(a[1] - b[1]), f(a[2] - b[2])];
}

function lengthSqSse(v: readonly number[]): number {
  return f(f(f(v[0] * v[0]) + f(v[1] * v[1])) + f(v[2] * v[2]));
}

/** 0x000D4E40: |v| */
export function vlength(v: readonly number[]): number { return scalarSqrt(lengthSqSse(v)); }

/** 0x000D4EA0: |v|^2 on the x87, (x*x + y*y) + z*z */
export function vlengthSq(v: readonly number[]): number { return lengthSqSse(v); }

/** 0x000D4EF0: |a - b|, summed dz, dx, dy */
export function vdistance(a: readonly number[], b: readonly number[]): number {
  const dz = f(a[2] - b[2]), dx = f(a[0] - b[0]), dy = f(a[1] - b[1]);
  return scalarSqrt(f(f(f(dz * dz) + f(dx * dx)) + f(dy * dy)));
}

/** 0x000D5010: v scaled to unit length, in place */
export function vnormalize(v: V3): V3 {
  const k = scalarDivSqrt(1, lengthSqSse(v));
  v[0] = f(k * v[0]); v[1] = f(k * v[1]); v[2] = f(k * v[2]);
  return v;
}

/** 0x000D4A10: v * s, in place */
export function vscale(v: V3, s: number): V3 {
  v[0] = f(v[0] * s); v[1] = f(v[1] * s); v[2] = f(v[2] * s);
  return v;
}

/** 0x0008DC30: v turned about z by `angle`, in place (x and y) */
export function vrotateZ(v: V3, angle: number): V3 {
  const c = fastCos(angle), s = fastSin(angle), x = v[0], y = v[1];
  v[0] = f(f(c * x) - f(s * y));
  v[1] = f(f(c * y) + f(x * s));
  return v;
}
